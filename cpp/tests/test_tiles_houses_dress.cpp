// Tile generator checks for the fronts and roofs of houses, part 2 of the buildings pass (see buildings_house.cpp):
//  * houses_fronts: the light of the fronts is the view's mirrored in the plane of a front, and what stands out of a
//    wall throws its shade on it exactly where that light puts it: drawn as solids, a wall with a sill or a hood out of
//    it is shaded kFrontShade tones in the core of the shadow and a tone in its fringe, every pixel as the ray from its
//    point toward the light says, the shadow reaching 2.5 times as far down as the thing stands out, and as far east;
//    nothing above the thing is shaded. On houses of every wall at 16, 24 and 32 pixels: under every sill of a front and
//    under the hood over a door, the first pixel of the wall below it is darker for the light of the fronts; the reveal
//    of every window shows along the top and the west of its hole, in the wall's own stuff and in shade, never along its
//    east side; a door's along the top and the west of its leaf. Every window but a slit has a sill; a front of stone has
//    quoins, of two storeys of stone or brick a string course, of timber or boards a plinth that stands out; and over
//    many seeds every head of a window, every dress of a door, gutters and downpipes, and every cap of a ridge come.
//  * houses_dormers: dormers come one, or three and more, never two: in a row at one height, as far apart, about the
//    axis of their front (on a house that is its own mirror image, its axis, in mirrored pairs), within the south slope
//    of the main roof, their ridges under its ridge, clear of the wings and towers that run into it; they come on many
//    houses, alone and in rows. At dusk a dormer's window is lit as the plan says (its lamp shows), by day never.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "../src/tiles/buildings_internal.hpp"
#include "../src/tiles/solids.hpp"
#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using building_detail::HousePlan;
using building_detail::plan_house;

namespace {

Building a_house(int w, int h, uint64_t seed, int plan = -1, int adds = -1) {
    Building b;
    b.x = 2, b.y = 3, b.w = w, b.h = h;
    b.plan = plan, b.adds = adds;
    b.seed = seed;
    b.smoke = 0;
    return b;
}

// Does the ray q + t l (t > 0) pass through the box lo, hi? (Slabs, worked out here anew.)
bool through(const building_detail::V3& q, const building_detail::V3& l, const building_detail::V3& lo, const building_detail::V3& hi) {
    double t0 = 1e-6, t1 = 1e18;
    const double o[3] = {q.x, q.y, q.z}, d[3] = {l.x, l.y, l.z}, a[3] = {lo.x, lo.y, lo.z}, b[3] = {hi.x, hi.y, hi.z};
    for (int k = 0; k < 3; ++k) {
        if (d[k] == 0) {
            if (o[k] < a[k] || o[k] > b[k]) return false;
            continue;
        }
        double p = (a[k] - o[k]) / d[k], r = (b[k] - o[k]) / d[k];
        if (p > r) std::swap(p, r);
        t0 = std::max(t0, p), t1 = std::min(t1, r);
    }
    return t0 <= t1;
}

}  // namespace

TEST_SUITE(houses_fronts) {
    using namespace building_detail;
    // ---- the light of the fronts: the view's, mirrored in the plane of a front
    const Projection view = standing_view(80);
    const V3 lv = view.to_light(), lf = front_light(view);
    CHECK(lf.x == lv.x && lf.y == -lv.y && lf.z == lv.z && lf.y > 0 && lf.x < 0, "the light of the fronts is (%.2f, %.2f, %.2f), the view's (%.2f, %.2f, %.2f)", lf.x, lf.y,
          lf.z, lv.x, lv.y, lv.z);
    // ---- a wall with a sill (or a hood) out of it, drawn as solids: every pixel of the wall is shaded as the ray from its
    // point toward the light says, the core kFrontShade tones, the fringe one
    for (const double out : {0.5, 1.0, 1.25, 2.0, 5.0}) {
        for (const bool hood : {false, true}) {
            Pic p(100, 100, 0);
            Solids so(p, view);
            const V3 wall_lo{10, 40, 0}, wall_hi{90, 60, 70}, lo{30, 60, hood ? 50.0 : 30.0}, hi{55, 60 + out, hood ? 53.0 : 32.0};
            so.box(wall_lo, wall_hi, [](const Surf&) { return building_detail::Paint{kPlaster, 5}; });
            so.box(lo, hi, [](const Surf&) { return building_detail::Paint{kStonePale, 6}; });
            so.shade_front(0, so.count());
            std::vector<uint8_t> core(100 * 100, 0);
            for (int y = 0; y < 100; ++y)
                for (int x = 0; x < 100; ++x)
                    if (so.owner(x, y) == 0) core[static_cast<std::size_t>(y) * 100 + x] = through(so.point(x, y), lf, lo, hi);
            int wrong = 0, shaded = 0, above = 0, lowest = -1, eastmost = -1;
            for (int y = 0; y < 100; ++y)
                for (int x = 0; x < 100; ++x) {
                    if (so.owner(x, y) != 0) continue;
                    const bool c = core[static_cast<std::size_t>(y) * 100 + x];
                    const bool fringe = !c && ((x > 0 && core[static_cast<std::size_t>(y) * 100 + x - 1]) || (y > 0 && core[static_cast<std::size_t>(y - 1) * 100 + x]));
                    const int want = c ? 5 - Solids::kFrontShade : (fringe ? 4 : 5);
                    wrong += p.get(x, y).tone != want;
                    if (!c) continue;
                    ++shaded;
                    const double z = so.point(x, y).z;
                    above += z > hi.z;
                    lowest = std::max(lowest, y);
                    eastmost = std::max(eastmost, x);
                }
            // (how far down and east it reaches: 2.5 times as far as the thing stands out, and as far, within a pixel)
            const double low = view.row(V3{0, wall_hi.y, lo.z - 2.5 * out}), east = hi.x + out;
            CHECK(wrong == 0 && shaded > 0 && above == 0 && std::fabs(lowest + 0.5 - low) <= 1.0 && std::fabs(eastmost + 0.5 - east) <= 1.0,
                  "a %s out %.2f: %d pixels of the wall not shaded as the light of the fronts says, %d shaded, %d above it; the shadow down to row %d (%.1f wanted), "
                  "east to column %d (%.1f wanted)", hood ? "hood" : "sill", out, wrong, shaded, above, lowest, low, eastmost, east);
        }
    }
    // ---- houses of every wall: under the sills and the hoods, the shade of the fronts; the reveals at the top and the west
    const Tint tint{0, 5};
    int houses = 0, sills = 0, unshaded = 0, hoods = 0, hoods_unshaded = 0, windows = 0, bad_reveals = 0, doors = 0, bad_doors = 0;
    std::set<int> heads, dresses, caps;
    int gutters = 0, pipes = 0, quoin_less = 0, courses_missing = 0, plinths_missing = 0, sill_less = 0;
    for (uint64_t seed = 1; seed <= 48; ++seed) {
        const int T = seed % 3 == 0 ? 16 : (seed % 3 == 1 ? 24 : 32);
        Building b = a_house(5 + static_cast<int>(seed % 4), 6 + static_cast<int>(seed % 3), seed * 977);
        b.wall = static_cast<int>(seed % 4);
        const Building s = settled(b, 4);
        const Scale S{T};
        const HousePlan P = plan_house(s);
        ++houses;
        for (const HousePlan::Volume& v : P.volumes) {
            heads.insert(v.head);
            if (v.role == HousePlan::behind || v.role == HousePlan::porch || v.top == HousePlan::cone) continue;
            quoin_less += v.wall == 1 && !v.quoins && v.role != HousePlan::tower;
            courses_missing += (v.wall == 1 || v.wall == 2) && v.storeys == 2 && v.role != HousePlan::tower && !v.course;
            plinths_missing += (v.wall == 0 || v.wall == 3) && v.role != HousePlan::tower && !v.plinth;
        }
        dresses.insert(P.over_door);
        caps.insert(P.cap);
        gutters += P.gutters, pipes += P.downpipes != 0;
        Pic lit(T * s.w, T * s.h, S.px(kBuildingReach)), flat(T * s.w, T * s.h, S.px(kBuildingReach));
        draw_house_checked(S, lit, s, tint, 0, 0, true);
        draw_house_checked(S, flat, s, tint, 0, 0, false);
        const Projection V = standing_view(P.h * T);
        const HouseDress dress = house_dress(S, s);
        // (a porch stands before the door and before what is beside it, up to the top of its roof: what it hides is not
        // looked at)
        double porch0 = 1e9, porch1 = -1e9;
        for (const HousePlan::Volume& v : P.volumes)
            if (v.role == HousePlan::porch) porch0 = (v.x0 - kHouseOver) * T - 1, porch1 = (v.x1 + kHouseOver) * T + 1;
        const auto behind_porch = [&](double x0, double x1) { return x0 < porch1 && porch0 < x1; };
        // under every sill of a front and every hood: the first pixel of the wall below it, a column east of its middle
        const auto under = [&](const HouseBox& bx) {
            const int x = static_cast<int>(std::floor((bx.x0 + bx.x1) / 2)) + 1;
            const int y = static_cast<int>(std::floor(V.row(V3{0, bx.y1, bx.z0}) - 0.5)) + 1;
            const int a = flat.get(x, y).tone, c = lit.get(x, y).tone;
            return c == std::max(0, a - Solids::kFrontShade) && a > c;
        };
        for (const HouseBox& bx : dress.sills) {
            if (bx.volume >= 100 || behind_porch(bx.x0, bx.x1)) continue;  // (a dormer's: under it, the roof)
            ++sills;
            unshaded += !under(bx);
        }
        for (const HouseBox& bx : dress.hoods) ++hoods, hoods_unshaded += !under(bx);
        // the reveals: of every window but a slit (its hole: the openings), along its top and its west side, in the wall's
        // own stuff and in shade; none along its east side
        const std::vector<BuildingOpening> open = building_openings(s, 4, T);
        const auto stuff = [](uint8_t r) { return r == kPlaster || r == kStone || r == building_detail::kBrick || r == kBoard; };
        int frames = 0;
        for (std::size_t k = 0; k < open.size(); ++k) {
            const BuildingOpening& o = open[k];
            const int x0 = o.x0 - T * s.x, x1 = o.x1 - T * s.x, y0 = o.y0 - T * s.y, y1 = o.y1 - T * s.y;
            if (o.door) {
                // the door's leaf: its reveal along the top of the leaf (under the head of its frame) and down its west side
                if (behind_porch(x0, x1)) continue;
                ++doors;
                const int post = S.px(3), head = S.px(4);
                bool good = true;
                for (int x = x0 + post; x < x1 - post; ++x) good = good && flat.get(x, y0 + head).tone <= 1;
                for (int y = y0 + head + 2; y < y1 - S.px(10); ++y) good = good && flat.get(x0 + post, y).tone <= 2;  // (above its steps)
                bad_doors += !good;
                continue;
            }
            if (x1 - x0 <= 2 * S.pick(2, 3, 4)) continue;  // (a slit)
            ++frames;
            if (behind_porch(x0, x1)) continue;
            ++windows;
            const int rt = S.pick(1, 2, 2), rw = S.pick(1, 1, 2);
            bool good = true;
            for (int x = x0; x < x1; ++x)
                for (int y = y0; y < y0 + rt; ++y) good = good && stuff(flat.get(x, y).ramp) && flat.get(x, y).tone <= 3;
            // (above the box of flowers that may stand in it)
            for (int y = y0 + rt; y < y1 - S.px(10); ++y)
                for (int x = x0; x < x0 + rw; ++x) good = good && stuff(flat.get(x, y).ramp) && flat.get(x, y).tone <= 3;
            for (int y = y0 + rt; y < y1 - S.px(10); ++y) good = good && !stuff(flat.get(x1 - 1, y).ramp);
            bad_reveals += !good;
        }
        // every window but a slit has a sill (a window in a dormer too)
        sill_less += static_cast<int>(dress.sills.size()) != frames;
    }
    CHECK(sills > 100 && unshaded == 0 && hoods > 3 && hoods_unshaded == 0, "%d houses: %d sills, %d without the shade under them; %d hoods, %d without it", houses, sills,
          unshaded, hoods, hoods_unshaded);
    CHECK(windows > 120 && bad_reveals == 0 && doors > houses / 2 && bad_doors == 0, "%d windows, %d without their reveal along the top and the west only; %d doors, %d without "
          "theirs", windows, bad_reveals, doors, bad_doors);
    CHECK(sill_less == 0 && quoin_less == 0 && courses_missing == 0 && plinths_missing == 0, "%d houses whose windows and sills do not match; fronts of stone without quoins %d, "
          "of two storeys without a string course %d, of timber or boards without a plinth %d", sill_less, quoin_less, courses_missing, plinths_missing);
    CHECK(heads.size() == 6 && dresses.size() == 3 && caps.size() == 3 && gutters > 5 && pipes > 3, "over %d houses: %zu heads of windows, %zu dresses of doors, %zu caps, "
          "%d with gutters, %d with downpipes", houses, heads.size(), dresses.size(), caps.size(), gutters, pipes);
}

TEST_SUITE(houses_dormers) {
    using namespace building_detail;
    int eligible = 0, with = 0, alone = 0, rows = 0, wrong = 0, mirrored = 0;
    for (int w = 5; w <= 10; ++w)
        for (int h = 5; h <= 9; ++h)
            for (uint64_t seed = 1; seed <= 10; ++seed) {
                const Building s = settled(a_house(w, h, seed * 7717 + static_cast<uint64_t>(w * 13 + h)), 2);
                std::string why;
                if (!check_building(s, 40, 40, why)) continue;
                const HousePlan P = plan_house(s);
                const HousePlan::Volume& m = P.volumes[0];
                if ((m.top == HousePlan::gable_x || m.top == HousePlan::hip) && m.roof != 3) ++eligible;
                const std::size_t n = P.dormers.size();
                if (n == 0) continue;
                ++with;
                alone += n == 1, rows += n >= 3;
                const std::string name = std::to_string(w) + "x" + std::to_string(h) + " seed " + std::to_string(static_cast<int>(seed));
                // one, or three and more; in a row at one height, as far apart, about the axis of their front
                bool ok = n != 2 && (m.top == HousePlan::gable_x || m.top == HousePlan::hip) && m.roof != 3;
                const double axis = P.symmetric ? P.axis : (P.fronts[0].volume == 0 ? P.fronts[0].axis : -1);
                const double mid = (P.dormers.front().x0 + P.dormers.back().x1) / 2;
                if (axis >= 0) ok = ok && std::fabs(mid - axis) < 1e-9;
                for (std::size_t i = 0; i < n; ++i) {
                    const HousePlan::Dormer& d = P.dormers[i];
                    ok = ok && d.y1 == P.dormers[0].y1 && d.foot == P.dormers[0].foot && d.zw == P.dormers[0].zw;
                    if (i > 0) ok = ok && std::fabs((d.x0 - P.dormers[i - 1].x0) - (P.dormers[1].x0 - P.dormers[0].x0)) < 1e-9 && d.x0 > P.dormers[i - 1].x1;
                    // within the south slope of the main roof, its ridge under the main ridge
                    const double ov = kHouseOver, ridge = d.zw + kHouseThick + m.pitch * (d.x1 - d.x0) / 2;
                    const double main_ridge = m.zw + kHouseThick + m.pitch * (m.top == HousePlan::hip ? std::min(m.x1 - m.x0, m.y1 - m.y0) : m.y1 - m.y0) / 2;
                    ok = ok && d.x0 - ov >= m.x0 - 1e-9 && d.x1 + ov <= m.x1 + 1e-9 && d.y1 < m.y1 && d.y0 > m.y0 && ridge <= main_ridge - 0.25 + 1e-9;
                    if (m.top == HousePlan::hip) {
                        // (inside the hips: at the height of its ridge the south slope spans as far in from either end as it is from the eaves)
                        const double in = (ridge - (m.zw + kHouseThick - m.pitch * ov)) / m.pitch;
                        ok = ok && d.x0 - ov >= m.x0 - ov + in - 1e-9 && d.x1 + ov <= m.x1 + ov - in + 1e-9;
                    }
                    // clear of the wings and the towers
                    for (const HousePlan::Volume& o : P.volumes)
                        if (o.role == HousePlan::wing || o.role == HousePlan::tower) ok = ok && (d.x1 + ov <= o.x0 - ov || d.x0 - ov >= o.x1 + ov);
                    // on a house that is its own mirror image, in mirrored pairs
                    if (P.symmetric) {
                        const HousePlan::Dormer& e = P.dormers[n - 1 - i];
                        ok = ok && d.mirror == static_cast<int>(n - 1 - i) && std::fabs(d.x0 + e.x1 - 2 * P.axis) < 1e-9;
                        mirrored += i == 0;
                    }
                }
                if (!ok && wrong++ < 5) CHECK(false, "%s: %zu dormers out of their rule", name.c_str(), n);
            }
    CHECK(wrong == 0 && eligible > 150 && with > eligible / 3 && alone > 30 && rows > 10 && mirrored > 4, "%d dormers out of their rule; %d roofs that may take them, %d with "
          "dormers, %d alone, %d in rows of three or more, %d houses that are their own mirror image", wrong, eligible, with, alone, rows, mirrored);
    // ---- at dusk a dormer's window shows its lamp as the plan says; by day never
    const int dusk = find_biome("twilight");
    int seen = 0, lamps_wrong = 0, lit = 0;
    for (uint64_t seed = 1; seed <= 200 && seen < 24; ++seed) {
        const Building s = settled(a_house(7 + static_cast<int>(seed % 3), 7 + static_cast<int>(seed % 2), seed * 31337), 2);
        const HousePlan P = plan_house(s);
        if (P.dormers.empty()) continue;
        ++seen;
        const int T = seed % 2 ? 32 : 16;
        const Scale S{T};
        for (const bool night : {true, false}) {
            Pic p(T * s.w, T * s.h, S.px(kBuildingReach));
            draw_house_checked(S, p, s, Tint{night ? dusk : 0, 5}, 0, 0, true);
            const std::vector<BuildingOpening> open = building_openings(s, 2, T);
            for (std::size_t i = 0; i < P.dormers.size(); ++i) {
                const BuildingOpening& o = open[open.size() - P.dormers.size() + i];
                int lamp = 0;
                for (int y = o.y0 - T * s.y; y < o.y1 - T * s.y; ++y)
                    for (int x = o.x0 - T * s.x; x < o.x1 - T * s.x; ++x) lamp += p.get(x, y).ramp == kLamp;
                lamps_wrong += (lamp > 0) != (night && P.dormers[i].lit);
                lit += night && P.dormers[i].lit;
            }
        }
    }
    CHECK(seen >= 12 && lamps_wrong == 0 && lit > 3, "%d houses with dormers: %d windows of dormers lit otherwise than their plan says, %d lit at dusk", seen, lamps_wrong, lit);
}
