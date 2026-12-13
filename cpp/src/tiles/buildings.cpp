// Tile generator: buildings, each designed whole from its footprint (see
// buildings.hpp). The kinds live in files of their own (buildings_*.cpp);
// this one lists them and does what they share.
#include "spritegen/tiles/buildings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

#include "buildings_internal.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/style.hpp"
#include "lines_internal.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/objects.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles {

namespace building_detail {

Inks building_inks(const Tint& t) {
    const Inks fr = framed_inks(t), as = ashlar_inks(t), br = brick_inks(t), pl = planks_inks(t), sh = shingles_inks(t), th = thatch_inks(t);
    Inks k;
    k.add(Ramp{});
    // (a style darkens or lightens the shadow by its colour: its alphas stay those of every style)
    const Style& style = style_of(t);
    const double shade_light = (world_of(t) == 0 ? 0.22 : 0.20) - (style.classic() ? 0.0 : 0.25 * (style.shadow - 1));
    const Ramp shade = ramp_of(t, Stuff::gloom, shade_light, 0.040, world_of(t) == 0 ? 270 : 255, 0.5);
    k.add(with_alpha(shade, 120));
    k.add(with_alpha(shade, 60));
    // the shadow of an object: that of the things and the poles, in their two steps
    Ramp thing;
    thing.fill(thing_shadow(t));
    k.add(with_alpha(thing, 92));
    k.add(with_alpha(thing, 46));
    k.add(fr.ramps[0]);
    k.add(fr.ramps[1]);
    k.add(fr.ramps[2]);
    k.add(ramp_of(t, Stuff::glow, 0.760, 0.120, 78));
    k.add(ramp_of(t, Stuff::wood, 0.460, 0.060, 55, 0.9));
    k.add(as.ramps[1]);
    k.add(as.ramps[2]);
    k.add(as.ramps[3]);
    k.add(as.ramps[0]);
    k.add(br.ramps[0]);
    k.add(br.ramps[1]);
    k.add(br.ramps[2]);
    k.add(br.ramps[3]);
    k.add(pl.ramps[1]);
    k.add(pl.ramps[2]);
    k.add(sh.ramps[1]);
    k.add(sh.ramps[0]);
    k.add(sh.ramps[5]);
    k.add(sh.ramps[4]);
    k.add(sh.ramps[10]);
    k.add(sh.ramps[9]);
    k.add(th.ramps[0]);
    k.add(th.ramps[3]);
    k.add(ramp_of(t, Stuff::metal, 0.340, 0.012, 250, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.500, 0.090, 150, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.500, 0.080, 245, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.500, 0.120, 25, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.660, 0.100, 80, 0.9));
    k.add(ramp_of(t, Stuff::leaf, 0.550, 0.120, 135));
    k.add(ramp_of(t, Stuff::bloom, 0.620, 0.170, 22));
    k.add(moss_ramp(t));
    const Ramp smoke = ramp_of(t, Stuff::white, 0.860, 0.012, 250, 0.6);
    k.add(with_alpha(smoke, 200));
    k.add(with_alpha(smoke, 130));
    const Inks sn = snow_inks(t), ic = ice_inks(t);
    k.add(sn.ramps[0]);
    k.add(sn.ramps[1]);
    k.add(ic.ramps[0]);
    // works and stations: the inks of their grounds
    const Inks tn = tin_inks(t), cu = copper_inks(t), ir = iron_inks(t), hu = hull_inks(t);
    k.add(tn.ramps[1]);
    k.add(tn.ramps[0]);
    k.add(tn.ramps[2]);
    k.add(tn.ramps[3]);
    k.add(tn.ramps[5]);
    k.add(cu.ramps[0]);
    k.add(cu.ramps[1]);
    k.add(cu.ramps[2]);
    k.add(cu.ramps[5]);
    k.add(ir.ramps[0]);
    k.add(hu.ramps[4]);
    k.add(hu.ramps[0]);
    k.add(hu.ramps[1]);
    k.add(hu.ramps[2]);
    k.add(ramp_of(t, Stuff::metal, 0.300, 0.060, 255, 0.9));
    k.add(ramp_of(t, Stuff::glow, 0.800, 0.110, 205));
    k.add(ramp_of(t, Stuff::glow, 0.780, 0.130, 75));
    k.add(ramp_of(t, Stuff::glow, 0.780, 0.140, 140));
    k.add(ramp_of(t, Stuff::glow, 0.660, 0.170, 25));
    const Ramp coal = ramp_of(t, Stuff::gloom, 0.620, 0.010, 250, 0.6);
    k.add(with_alpha(coal, 215));
    k.add(with_alpha(coal, 140));
    // objects: wood as the fences have it, new, worn and old; hessian; the light of a bulb; white paint
    for (int w = 0; w < 3; ++w) k.add(line_detail::wood_ramp(t, w));
    k.add(ramp_of(t, Stuff::straw, 0.640, 0.055, 72, 0.9));
    k.add(ramp_of(t, Stuff::glow, 0.860, 0.050, 95));
    k.add(ramp_of(t, Stuff::dye, 0.800, 0.018, 95, 0.9));
    // the grime of objects: an olive moss of little colour, made of the stuff of stone, which every biome keeps much as
    // it is (the moss of the ground turns teal at dusk, and on a crate it read as cyan dots); glass that shows the sky
    k.add(ramp_of(t, Stuff::stone, 0.470, 0.048, 105, 0.9));
    k.add(ramp_of(t, Stuff::white, 0.780, 0.045, 225, 0.8));
    k.add(ramp_of(t, Stuff::metal, 0.520, 0.016, 235, 1.0));
    // the lines that run on into objects, as the lines have them
    const Inks copper = line_detail::pipe_line_inks(t, 1), iron = line_detail::pipe_line_inks(t, 0), conduit = line_detail::conduit_line_inks(t, 0);
    k.add(copper.ramps[1]);
    k.add(copper.ramps[3]);
    k.add(copper.ramps[4]);
    k.add(iron.ramps[1]);
    k.add(iron.ramps[3]);
    k.add(conduit.ramps[1]);
    k.add(conduit.ramps[2]);
    return k;
}

std::vector<uint8_t> symmetric_row(int n, int rule, int steps, uint64_t bits) {
    std::vector<uint8_t> a(static_cast<std::size_t>(std::max(n, 0)), 0);
    for (int i = 0; i < (n + 1) / 2; ++i)
        if ((bits >> i) & 1) a[static_cast<std::size_t>(i)] = a[static_cast<std::size_t>(n - 1 - i)] = 1;
    for (int s = 0; s < steps; ++s) {
        std::vector<uint8_t> b(a.size());
        for (int i = 0; i < n; ++i) {
            const int l = i > 0 ? a[static_cast<std::size_t>(i - 1)] : 0, c = a[static_cast<std::size_t>(i)];
            const int r = i + 1 < n ? a[static_cast<std::size_t>(i + 1)] : 0;
            b[static_cast<std::size_t>(i)] = static_cast<uint8_t>((rule >> (l * 4 + c * 2 + r)) & 1);
        }
        a = b;
    }
    return a;
}

// The cyclic automaton of the smoke, settled into waves: every cell moves on
// at every step, so that the picture is the same again after kSmokeFrames.
const Grid& smoke_waves() {
    static const Grid settled = [] {
        const int kSide = 12;
        const auto lively = [](const Grid& g) {
            const Grid next = cyclic(g, kSmokeFrames, 1, true, 1);
            for (std::size_t i = 0; i < g.v.size(); ++i)
                if (next.v[i] != (g.v[i] + 1) % kSmokeFrames) return false;
            return true;
        };
        for (uint64_t attempt = 0; attempt < 64; ++attempt) {
            const Grid g = cyclic(random_states(kSide, 8, kSmokeFrames, FeatureRng(attempt, salt("smoke_waves"))), kSmokeFrames, 1, true, 400);
            if (lively(g)) return g;
        }
        Grid plain(kSide, 8);  // waves in step all the way across: not reached in practice
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < kSide; ++x) plain.at(x, y) = static_cast<uint8_t>((x + y) % kSmokeFrames);
        return plain;
    }();
    return settled;
}

// Smoke rising from a flue at (fx, fy): a plume that widens and leans with
// the wind. Its puffs are the waves of the settled automaton, a cell of them
// per16 / 16 pixels (two on tiles of 32, one and a half on tiles of 24; two
// again on tiles of 16, where the plume is half as high, so that it rises in
// a puff or two rather than in shreds), carried up a cell a frame: the waves
// repeat every eight cells up, so the loop closes after kSmokeFrames at every
// size. The puffs are lit on the side of the light and shaded on the other,
// and thin out as they rise.
void smoke(const Scale& S, Pic& p, int fx, int fy, int frame, bool heavy, int high) {
    const Grid& waves = smoke_waves();
    const int kHigh = high > 0 ? std::min(high, S.px(46)) : S.px(46), kLeft = S.px(14), kWide = S.px(heavy ? 56 : 44), per16 = S.pick(32, 24, 32);
    std::vector<int8_t> state(static_cast<std::size_t>(kWide) * (kHigh + 2), -1);  // -1: no smoke
    const auto cell = [&](int x, int y) -> int {
        const int i = x - (fx - kLeft), j = fy - y;
        if (i < 0 || i >= kWide || j < 0 || j > kHigh + 1) return -1;
        return state[static_cast<std::size_t>(j) * kWide + static_cast<std::size_t>(i)];
    };
    for (int h = 1; h <= kHigh; ++h) {
        const int y = fy - h, lean = h / 3, half = heavy ? S.px(3) + h / 4 : S.px(2) + h / 5;
        for (int dx = -half; dx <= half; ++dx) {
            const int x = fx + lean + dx;
            const int st = waves.get(floor_div((x - fx) * 16, per16), floor_div(y * 16, per16) + frame);
            const int edge = half - std::abs(dx);
            if (st >= 6 || (edge <= 1 && st >= 4)) continue;   // the gaps between the puffs, and their ragged sides
            if (h > kHigh - S.px(14) && (st >= 3 || edge <= 1)) continue;  // thinner at the top
            const int i = x - (fx - kLeft);
            if (i >= 0 && i < kWide) state[static_cast<std::size_t>(h) * kWide + static_cast<std::size_t>(i)] = static_cast<int8_t>(st);
        }
    }
    // Shreds of fewer than three pixels' company blow away, and small holes
    // close (a dark dot in a puff would look back like an eye): first the
    // pixels of a hole that have five of their neighbours in the smoke, then
    // those that have seven.
    for (int pass = 0; pass < 2; ++pass) {
        const std::vector<int8_t> before = state;
        const auto was = [&](int i, int j) {
            return i >= 0 && i < kWide && j >= 0 && j <= kHigh + 1 && before[static_cast<std::size_t>(j) * kWide + static_cast<std::size_t>(i)] >= 0;
        };
        for (int j = 1; j <= kHigh; ++j)
            for (int i = 0; i < kWide; ++i) {
                int company = 0;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di) company += (di || dj) && was(i + di, j + dj);
                const std::size_t at = static_cast<std::size_t>(j) * kWide + static_cast<std::size_t>(i);
                if (pass == 0 && before[at] >= 0 && company < 3) state[at] = -1;
                if (before[at] < 0 && company >= (pass == 0 ? 5 : 7)) state[at] = 5;
            }
    }
    for (int h = 1; h <= kHigh; ++h)
        for (int i = 0; i < kWide; ++i) {
            const int x = fx - kLeft + i, y = fy - h;
            const int st = cell(x, y);
            if (st < 0) continue;
            const bool lit = cell(x - 1, y) < 0 || cell(x, y - 1) < 0;
            const bool dark = cell(x + 1, y) < 0 || cell(x, y + 1) < 0;
            int tone = lit && !dark ? 7 : (dark && !lit ? 4 : (st <= 2 ? 6 : 5));
            if (h > kHigh * 2 / 3) tone -= 1;  // thinning out
            if (heavy) p.put(x, y, h > kHigh / 2 ? kSmokeHeavyThin : kSmokeHeavy, tone - 1);
            else p.put(x, y, h > kHigh / 2 ? kSmokeThin : kSmoke, tone);
        }
}

namespace {

const std::vector<const Kind*>& kinds() {
    static const std::vector<const Kind*> all = {&house_kind(), &rampart_kind(), &hall_kind(), &module_kind()};
    return all;
}

}  // namespace

const Kind* kind_of(std::string_view name) {
    for (const Kind* k : kinds())
        if (name == k->info.name) return k;
    return nullptr;
}

Scale scale_of(int tile) { return Scale{tile <= 16 ? 16 : (tile <= 24 ? 24 : 32)}; }

Image drawn(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame, int part) {
    Pic p(S.T * s.w, S.T * s.h, S.px(kBuildingReach));
    kind_of(s.kind)->draw(S, p, s, tint, std::clamp(weather, 0, 2), ((frame % kSmokeFrames) + kSmokeFrames) % kSmokeFrames, part);
    return render(p.c, inks, sprite_smoothing(S.T));
}

std::vector<Box> drawn_keep_out(const Scale& S, const Building& b) {
    Building still = b;
    still.smoke = 0;
    // (as it is drawn, its edges smoothed on tiles of 24 and 32)
    const Tint tint{0, b.seed};
    const Image img = drawn(S, still, tint, building_inks(tint), 0, 0, 0);
    const int M = S.px(kBuildingReach);
    const auto at = [&](int x, int y) { return (img.get(x + M, y + M) >> 24) != 0; };
    std::vector<Box> out;
    // runs of what it draws, row by row; a run as the row above has it lengthens that box
    std::vector<Box> open;
    for (int y = -M; y < S.T * b.h + M; ++y) {
        std::vector<Box> row;
        for (int x = -M; x < S.T * b.w + M;) {
            if (!at(x, y)) {
                ++x;
                continue;
            }
            int e = x;
            while (e < S.T * b.w + M && at(e, y)) ++e;
            row.push_back({x, y, e, y + 1});
            x = e;
        }
        std::vector<Box> next;
        for (Box r : row) {
            bool joined = false;
            for (Box& o : open)
                if (!joined && o.x0 == r.x0 && o.x1 == r.x1 && o.y1 == y) {
                    o.y1 = y + 1;
                    next.push_back(o);
                    o.x0 = o.x1 = 0;  // (taken)
                    joined = true;
                }
            if (!joined) next.push_back(r);
        }
        for (const Box& o : open)
            if (o.x1 > o.x0) out.push_back(o);
        open = next;
    }
    for (const Box& o : open) out.push_back(o);
    return out;
}

}  // namespace building_detail

using namespace building_detail;

int building_reach(int tile) { return scale_of(tile).px(kBuildingReach); }

bool Building::operator==(const Building& o) const {
    return kind == o.kind && x == o.x && y == o.y && w == o.w && h == o.h && storeys == o.storeys && wall == o.wall && roof == o.roof && shape == o.shape &&
           paint == o.paint && smoke == o.smoke && plan == o.plan && adds == o.adds && seed == o.seed;
}

const std::vector<BuildingKind>& building_kinds() {
    static const std::vector<BuildingKind> all = [] {
        std::vector<BuildingKind> out;
        for (const Kind* k : kinds()) out.push_back(k->info);
        return out;
    }();
    return all;
}

const BuildingKind* find_building_kind(std::string_view name) {
    for (const BuildingKind& k : building_kinds())
        if (name == k.name) return &k;
    return nullptr;
}

const std::vector<BuildingChoice>& building_choices(std::string_view kind) {
    static const std::vector<BuildingChoice> none;
    const Kind* k = kind_of(kind);
    return k ? k->choices : none;
}

int* building_choice(Building& b, std::string_view key) {
    if (key == "storeys") return &b.storeys;
    if (key == "wall") return &b.wall;
    if (key == "roof") return &b.roof;
    if (key == "shape") return &b.shape;
    if (key == "paint") return &b.paint;
    if (key == "smoke") return &b.smoke;
    if (key == "plan") return &b.plan;
    if (key == "adds") return &b.adds;
    return nullptr;
}

int building_choice(const Building& b, std::string_view key) {
    Building copy = b;
    const int* v = building_choice(copy, key);
    return v ? *v : -1;
}

bool check_building(const Building& b, int W, int H, std::string& error, int tile) {
    const Kind* k = kind_of(b.kind);
    if (!k) {
        std::string known;
        for (const Kind* e : kinds()) known += (known.empty() ? "" : ", ") + std::string(e->info.name);
        error = "no kind of building called '" + b.kind + "' (there are: " + known + ")";
        return false;
    }
    const BuildingKind& info = k->info;
    const std::string name = "a " + b.kind + " at " + std::to_string(b.x) + ", " + std::to_string(b.y);
    if (b.w < info.min_w || b.h < info.min_h || b.w > info.max_w || b.h > info.max_h) {
        error = name + " is " + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles; a " + b.kind + " is " + std::to_string(info.min_w) + " to " +
                std::to_string(info.max_w) + " tiles wide and " + std::to_string(info.min_h) + " to " + std::to_string(info.max_h) + " high";
        return false;
    }
    if (b.x < 0 || b.y < 0 || b.x + b.w > W || b.y + b.h > H) {
        error = name + " (" + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles) does not lie inside the map of " + std::to_string(W) + " x " +
                std::to_string(H) + " tiles";
        return false;
    }
    for (const char* key : {"storeys", "wall", "roof", "shape", "paint", "smoke", "plan", "adds"}) {
        const int v = building_choice(b, key);
        std::size_t n = 0;
        for (const BuildingChoice& c : k->choices)
            if (std::string_view(c.key) == key) n = c.values.size();
        if (v < -1 || v >= static_cast<int>(n)) {
            error = name + ": its " + key + " is " + std::to_string(v) + ", which is not one of the choices" + (n == 0 ? " (a " + b.kind + " has none)" : "");
            return false;
        }
    }
    const std::string why = k->refuse(scale_of(tile), b);
    if (!why.empty()) {
        error = name + ": " + why;
        return false;
    }
    return true;
}

Building settled(const Building& b, uint64_t map_seed) {
    Building s = b;
    if (s.seed == 0) s.seed = mix64(map_seed ^ mix64(salt("building") + static_cast<uint64_t>(b.x) * 0x10001ull + static_cast<uint64_t>(b.y) * 0x1000193ull)) | 1;
    const Kind* k = kind_of(s.kind);
    if (!k) return s;
    FeatureRng rng(s.seed, salt(s.kind + "_choices"));
    k->settle(s, rng);
    return s;
}

Image draw_building(const Building& b, const Tint& tint, uint64_t map_seed, int weather, int frame, int tile) {
    const Building s = settled(b, map_seed);
    if (!kind_of(s.kind)) return Image{};
    return drawn(scale_of(tile), s, tint, building_inks(tint), weather, frame, 0);
}

Image draw_building_before(const Building& b, const Tint& tint, uint64_t map_seed, int weather, int frame, int tile) {
    const Building s = settled(b, map_seed);
    if (s.kind != "hall" && s.kind != "rampart" && s.kind != "module") return Image{};
    return draw_before(scale_of(tile), s, tint, building_inks(tint), weather, frame, 0);
}

Image draw_buildings(const std::vector<Building>& list, int W, int H, const Tint& tint, uint64_t map_seed, int weather, int frame, int tile) {
    return draw_standing(list, {}, W, H, tint, map_seed, weather, frame, tile);
}

std::vector<BuildingOpening> building_openings(const Building& b, uint64_t map_seed, int tile) {
    const Building s = settled(b, map_seed);
    const Kind* k = kind_of(s.kind);
    if (!k) return {};
    const Scale S = scale_of(tile);
    std::vector<BuildingOpening> out = k->openings(S, s);
    const int ox = s.x * S.T, oy = s.y * S.T;
    for (BuildingOpening& o : out) o.x0 += ox, o.x1 += ox, o.y0 += oy, o.y1 += oy;
    return out;
}

std::vector<Box> building_ground(const Building& b, uint64_t map_seed, int tile) {
    const Kind* k = kind_of(b.kind);
    if (!k) return {};
    std::vector<Box> out = k->ground(scale_of(tile), settled(b, map_seed));
    for (Box& r : out) r.x0 += b.x, r.x1 += b.x, r.y0 += b.y, r.y1 += b.y;
    return out;
}

std::vector<std::string> building_parts(const Building& b, uint64_t map_seed) {
    std::vector<std::string> out;
    if (b.kind == "house") {
        const HousePlan P = plan_house(settled(b, map_seed));
        for (const HousePlan::Volume& v : P.volumes)
            switch (v.role) {
                case HousePlan::wing: out.push_back("wing"); break;
                case HousePlan::behind: out.push_back("wing behind"); break;
                case HousePlan::annex: out.push_back("annex"); break;
                case HousePlan::porch: out.push_back("porch"); break;
                case HousePlan::tower: out.push_back(P.plan == 4 ? "tower" : "turret"); break;
                default: break;
            }
    } else if (b.kind == "hall") {
        const HallPlan P = plan_hall(settled(b, map_seed));
        for (const int part : P.parts) out.push_back(hall_part_name(part));
    } else if (b.kind == "module") {
        const ModulePlan P = plan_module(settled(b, map_seed));
        for (const int part : P.parts) out.push_back(module_part_name(part));
    } else if (b.kind == "rampart") {
        const RampartPlan P = plan_rampart(settled(b, map_seed));
        out.push_back(P.gate.twin ? "gatehouse with towers" : "gatehouse");
        for (const RampartPlan::Tower& t : P.towers)
            if (t.role == RampartPlan::Tower::wall) out.push_back("wall tower");
    }
    return out;
}

std::vector<HouseDetail> house_details(const Building& b, uint64_t map_seed, int tile) {
    if (b.kind != "house") return {};
    const Scale S = scale_of(tile);
    std::vector<HouseDetail> out = house_details_of(S, settled(b, map_seed));
    for (HouseDetail& d : out) d.x += b.x * S.T, d.y += b.y * S.T;
    return out;
}

int building_frames(const std::vector<Building>& list, uint64_t map_seed) {
    for (const Building& b : list) {
        const Kind* k = kind_of(b.kind);
        if (k && k->moves(settled(b, map_seed))) return kSmokeFrames;
    }
    return 1;
}

std::vector<Box> building_keep_out(const std::vector<Building>& list, uint64_t map_seed, int tile) {
    const Scale S = scale_of(tile);
    const int T = S.T;
    std::vector<Box> out;
    for (const Building& b : list) {
        // every pixel it draws (but its smoke), with its shadow and its step; a house's garden, a rampart's court are free
        if (!kind_of(b.kind)) continue;
        for (const Box& r : drawn_keep_out(S, settled(b, map_seed))) out.push_back({r.x0 + b.x * T, r.y0 + b.y * T, r.x1 + b.x * T, r.y1 + b.y * T});
    }
    return out;
}

}  // namespace spritegen::tiles
