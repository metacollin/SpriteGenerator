// Tile generator checks for the solids of the one projection (cpp/src/tiles/solids.hpp) and the stack of a hall:
//  * solids: a level circle at height z is the same circle as on the ground, moved up z rows (a disc, the top of a
//    cylinder); a band round an upright cylinder is the front half of a circle; the nearer part stays whatever the
//    order the parts are drawn in; the shadow on the ground follows the rule of the lines (what stands z up falls
//    0.4 z to the east and 0.2 z to the south), in two steps; a box shows its top and its south face, never an east
//    or west one; a cylinder lying north-south shows its south end as a whole circle, one lying west-east no end; a
//    cone, a pyramid and a dome are lit on the west
//  * solids_stack: the stack of a hall at 16, 24 and 32 pixels: on its middle column a band of stone lies lower
//    than at its sides, by about its radius, every column of it on the front half of a circle as the edge of its
//    crown is; its foot follows the slope of the roof; its crown's top is a whole circle; its shade falls on the roof
//    to the east and the south of it
#include <algorithm>
#include <cmath>
#include <set>
#include <utility>
#include <vector>

#include "../src/tiles/solids.hpp"
#include "check.hpp"
#include "spritegen/detmath.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using namespace spritegen::tiles::building_detail;

namespace {

// The pixels of a canvas drawn in a ramp.
std::set<std::pair<int, int>> pixels(const Pic& p, uint8_t ramp) {
    std::set<std::pair<int, int>> out;
    for (int y = -p.M; y < p.c.h - p.M; ++y)
        for (int x = -p.M; x < p.c.w - p.M; ++x)
            if (p.get(x, y).ramp == ramp) out.insert({x, y});
    return out;
}

std::set<std::pair<int, int>> moved(const std::set<std::pair<int, int>>& s, int dx, int dy) {
    std::set<std::pair<int, int>> out;
    for (const auto& [x, y] : s) out.insert({x + dx, y + dy});
    return out;
}

Paint plain(uint8_t ramp) {
    return Paint{ramp, 5};
}

}  // namespace

TEST_SUITE(solids) {
    // A level circle at height z: the circle on the ground moved up z rows, a disc and the top of a cylinder alike.
    for (const double r : {3.0, 5.5, 9.0, 12.5})
        for (const double cx : {40.0, 40.5}) {
            Pic ground(80, 80, 0);
            Solids(ground).disc(V3{cx, 60, 0}, r, [](const Surf&) { return plain(kStone); });
            const std::set<std::pair<int, int>> flat = pixels(ground, kStone);
            CHECK(!flat.empty(), "a disc of radius %.1f draws nothing", r);
            // round: as wide as it is high on the screen, and its own mirror image across and up and down
            int x0 = 99, x1 = -99, y0 = 99, y1 = -99;
            for (const auto& [x, y] : flat) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            CHECK(x1 - x0 == y1 - y0 || std::fabs((x1 - x0) - (y1 - y0)) <= 1, "a level disc of radius %.1f is %d wide and %d high on the screen", r, x1 - x0 + 1, y1 - y0 + 1);
            int odd = 0;
            for (const auto& [x, y] : flat) odd += !flat.count({x0 + x1 - x, y}) + !flat.count({x, y0 + y1 - y});
            CHECK(odd == 0, "a level disc of radius %.1f is not its own mirror image (%d pixels)", r, odd);
            for (const int z : {1, 7, 20, 33}) {
                Pic up(80, 80, 0);
                Solids(up).disc(V3{cx, 60, static_cast<double>(z)}, r, [](const Surf&) { return plain(kStone); });
                CHECK(pixels(up, kStone) == moved(flat, 0, -z), "a disc of radius %.1f at height %d is not the disc on the ground moved up %d rows", r, z, z);
                Pic top(80, 80, 0);
                Solids(top).cylinder(V3{cx, 60, 0}, r, z, [](const Surf& f) { return plain(f.face == Face::top ? kStone : kBrick); });
                CHECK(pixels(top, kStone) == moved(flat, 0, -z), "the top of a cylinder of radius %.1f, %d high, is not the circle on the ground moved up", r, z);
            }
        }

    // A band round an upright cylinder is the front half of a circle: on every column the band lies where the front of
    // the level circle at its height is, lowest in the middle; at the sides it has risen by nearly the radius.
    for (const double r : {4.0, 7.0, 9.0, 14.0}) {
        Pic p(80, 120, 0);
        const double cx = 40, cy = 90, zb = 30;
        Solids(p).cylinder(V3{cx, cy, 0}, r, 60, [&](const Surf& f) { return plain(f.face == Face::side && f.p.z >= zb && f.p.z < zb + 1 ? kStonePale : kBrick); });
        int wrong = 0, mid = -1, side = -1;
        for (int x = static_cast<int>(cx - r); x < static_cast<int>(cx + r); ++x) {
            const double dx = x + 0.5 - cx;
            if (std::fabs(dx) >= r) continue;
            int row = -1;
            for (int y = 0; y < 120 && row < 0; ++y)
                if (p.get(x, y).ramp == kStonePale) row = y;
            const double want = cy + std::sqrt(r * r - dx * dx) - zb - 0.5;  // the middle of the band's row on the screen
            wrong += row < 0 || std::fabs(row - want) > 1.0;
            if (std::fabs(dx) < 1) mid = row;
            if (x == static_cast<int>(cx - r)) side = row;
        }
        CHECK(wrong == 0, "radius %.1f: on %d columns the band round the cylinder is not on the front half of the circle at its height", r, wrong);
        const double edge = std::sqrt(r * r - (r - 0.5) * (r - 0.5));  // what the outermost column has fallen already
        CHECK(mid - side >= std::floor(r - edge) - 1 && mid - side <= std::ceil(r - edge) + 1, "radius %.1f: the band lies %d rows lower in the middle than at its side",
              r, mid - side);
    }

    // The nearer part stays, whatever the order the parts are drawn in: a crate before a barrel and a post behind both.
    {
        const auto scene = [](int order) {
            Pic p(64, 96, 8);
            Solids so(p);
            const auto box = [&] { so.box(V3{10, 40, 0}, V3{36, 66, 26}, [](const Surf& f) { return plain(f.face == Face::top ? kBoardPale : kBoard); }); };
            const auto barrel = [&] { so.revolve(V3{36, 62, 0}, 29, [](double s) { return 8 + 1.6 * (1 - (2 * s / 29 - 1) * (2 * s / 29 - 1)); }, [](const Surf&) { return plain(kWood); }); };
            const auto post = [&] { so.cylinder(V3{24, 30, 0}, 1.4, 70, [](const Surf&) { return plain(kIron); }); };
            if (order == 0) box(), barrel(), post();
            else if (order == 1) post(), barrel(), box();
            else barrel(), post(), box();
            return p.c.px;
        };
        const auto a = scene(0);
        CHECK(a == scene(1) && a == scene(2), "the parts come out otherwise when drawn in another order");
        // and the barrel, which stands in front of the crate's south-east corner, hides it there
        Pic p(64, 96, 8);
        Solids so(p);
        so.box(V3{10, 40, 0}, V3{36, 66, 26}, [](const Surf&) { return plain(kBoard); });
        so.revolve(V3{36, 62, 0}, 20, [](double) { return 7.0; }, [](const Surf&) { return plain(kWood); });
        CHECK(p.get(35, 50).ramp == kWood && p.get(14, 50).ramp == kBoard, "the nearer barrel does not hide the crate");
    }

    // The shadow on the ground follows the rule of the lines: what stands z up falls 0.4 z to the east and 0.2 z to the
    // south, in two steps (a core and a fringe), and nothing falls toward the light.
    for (const int h : {20, 40, 72}) {
        Pic p(40, 40, 64);
        Solids so(p);
        const double fx = 10.5, fy = 20.5;
        so.cylinder(V3{fx, fy, 0}, 1.2, h, [](const Surf&) { return plain(kIron); });
        so.shadow(0, so.count(), kThingShade, kThingShade2);
        const std::set<std::pair<int, int>> core = pixels(p, kThingShade), fringe = pixels(p, kThingShade2);
        CHECK(!core.empty() && !fringe.empty(), "a post %d high casts no shadow in two steps", h);
        int far_x = -999, far_y = -999, toward = 0;
        for (const auto& [x, y] : core) {
            if (x > far_x) far_x = x, far_y = y;
            toward += x < static_cast<int>(fx) - 2 || y < static_cast<int>(fy) - 2;
        }
        const double ex = fx + kShadowEast * h, ey = fy + kShadowSouth * h;
        CHECK(std::fabs(far_x + 0.5 - ex) <= 1.5 && std::fabs(far_y + 0.5 - ey) <= 1.5, "a post %d high: its shadow ends at %d, %d, not at %.1f, %.1f", h, far_x, far_y, ex, ey);
        CHECK(toward == 0, "a post %d high: %d pixels of its shadow fall toward the light", h, toward);
        // the shadow of the light: a point of the ground that the post keeps from it, and one beside its shadow that it does not
        CHECK(!so.lit(V3{fx + 0.4 * h * 0.5, fy + 0.2 * h * 0.5, 0}) && so.lit(V3{fx - 3, fy + 4, 0}), "a post %d high: the light is not kept off the ground behind it", h);
    }

    // A cylinder that lies from north to south shows its south end as a whole circle; one that lies from west to east
    // shows no end at all (its ends face east and west).
    for (const double r : {4.0, 7.5, 11.0}) {
        Pic p(80, 80, 0);
        Solids so(p);
        so.lying(V3{40, 30, 20}, V3{40, 64, 20}, r, [](const Surf& f) { return plain(f.face == Face::south ? kStone : kBrick); });
        const std::set<std::pair<int, int>> end = pixels(p, kStone);
        int x0 = 99, x1 = -99, y0 = 99, y1 = -99, odd = 0;
        for (const auto& [x, y] : end) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        for (const auto& [x, y] : end) odd += !end.count({x0 + x1 - x, y}) + !end.count({x, y0 + y1 - y});
        const double area = static_cast<double>(end.size()), want = detmath::kPi * r * r;
        CHECK(odd == 0 && std::abs((x1 - x0) - (y1 - y0)) <= 1 && std::fabs(area - want) < 0.15 * want + 4 && std::fabs((y0 + y1 + 1) * 0.5 - (64 - 20)) <= 0.5,
              "radius %.1f: the south end of a cylinder lying north-south is not a whole circle round its axis (%zu pixels, %d x %d)", r, end.size(), x1 - x0 + 1,
              y1 - y0 + 1);
        Pic q(80, 80, 0);
        std::set<int> faces;
        Solids(q).lying(V3{20, 40, 20}, V3{60, 40, 20}, r, [&](const Surf& f) {
            faces.insert(static_cast<int>(f.face));
            return plain(kBrick);
        });
        CHECK(faces == std::set<int>({static_cast<int>(Face::side)}), "radius %.1f: a cylinder lying west to east shows its ends", r);
    }
    // A cone, a pyramid and a dome: they reach as high on the screen as their tips, and are lit on the west, in shade on
    // the east.
    for (int shape = 0; shape < 3; ++shape) {
        Pic p(80, 80, 0);
        Solids so(p);
        const auto skin = [](const Surf& f) { return Paint{kStone, f.band}; };
        if (shape == 0) so.cone(V3{40, 50, 0}, 12, 24, skin);
        else if (shape == 1) so.pyramid(V3{40, 50, 0}, 12, 12, 24, skin);
        else so.dome(V3{40, 50, 0}, 12, 9, skin);
        int top = 99;
        for (const auto& [x, y] : pixels(p, kStone)) top = std::min(top, y);
        const int high = shape == 2 ? 9 : 24, west = p.get(32, 50 - high / 3).tone, east = p.get(47, 50 - high / 3).tone;
        // (its tip lies high rows up, a point at the corner of a pixel, so the row under it may be the first drawn; the back
        // of a dome rises higher on the screen than its tip, never by more than its radius)
        CHECK(top <= 50 - high + 1 && top >= 50 - high - 13 && west > east, "shape %d: its top on row %d; west tone %d, east tone %d", shape, top, west, east);
    }

    // A box shows its top and its south face, never a face that looks east or west; the top is lit, the front darker.
    {
        Pic p(64, 64, 0);
        Solids so(p);
        std::set<int> faces;
        so.box(V3{20, 30, 0}, V3{40, 50, 16}, [&](const Surf& f) {
            faces.insert(static_cast<int>(f.face));
            return Paint{kStone, f.band};
        });
        CHECK(faces == std::set<int>({static_cast<int>(Face::top), static_cast<int>(Face::south)}), "a box shows %zu kinds of face", faces.size());
        CHECK(p.get(30, 20).tone > p.get(30, 45).tone, "the top of a box (tone %d) is no lighter than its south face (tone %d)", p.get(30, 20).tone, p.get(30, 45).tone);
        // on the screen its top is as many rows as it is deep, its front as many as it is high
        int top = 0, front = 0;
        for (int y = 0; y < 64; ++y) {
            const Ink i = p.get(30, y);
            top += i.ramp == kStone && i.tone == light_band(V3{0, 0, 1});
            front += i.ramp == kStone && i.tone == light_band(V3{0, 1, 0});
        }
        CHECK(top == 20 && front == 16, "a box 20 deep and 16 high shows %d rows of top and %d of front on its middle column", top, front);
    }
}

TEST_SUITE(solids_stack) {
    for (const int T : {16, 24, 32}) {
        const Scale S{T};
        // a hall seven tiles high with a front of one storey: its roof's south slope from the ridge down to the eaves
        const int H = 7 * T, Hf = S.px(96), R = H - Hf, ridge = std::clamp(R / 7, S.px(6), S.px(10)) + S.px(4), eave = R + S.px(2);
        Pic p(6 * T, H, S.px(kBuildingReach));
        p.rect(0, ridge, 6 * T, eave, kTin, 5);
        const StackPlan st = hall_stack(S, H, Hf, ridge, S.px(28));
        draw_stack(S, p, st, 7, false, ridge, eave);
        const double r = st.r;
        // the shaft: on each column the first band of stone below the crown (the crown is stone too: skip its runs). The
        // stack rises above the rectangle of the hall, where the rows are below 0.
        const int none = -1 << 20;
        int wrong = 0, mid = none, side = none, foot_wrong = 0;
        const int band = S.px(24), stone = S.px(4);
        const double neck = st.top - st.crown_h, band_top = neck - (band - stone);  // the height of the top of the first band
        for (int x = static_cast<int>(std::floor(st.x - r)); x <= static_cast<int>(std::ceil(st.x + r)); ++x) {
            const double dx = x + 0.5 - st.x;
            if (std::fabs(dx) >= r) continue;
            const double front = std::sqrt(r * r - dx * dx), crown = std::sqrt(static_cast<double>(st.crown * st.crown) - dx * dx);
            // the first row of the band on this column, below the crown's round side
            const int below = static_cast<int>(std::ceil(st.gy + crown - neck)) + 1;
            int row = none;
            for (int y = below; y < eave && row == none; ++y)
                if (p.get(x, y).ramp == kStonePale) row = y;
            const double want = st.gy + front - band_top;  // where the front of the level circle of the band's top lies on the screen
            wrong += row == none || std::fabs(row + 0.5 - want) > 1.0;
            if (std::fabs(dx) < 1) mid = row;
            if (x == static_cast<int>(std::floor(st.x - r))) side = row;
            // its foot: the lowest row of the stack on the column is where the front of its base meets the slope of the roof
            int low = none;
            for (int y = below; y < eave + 4; ++y)
                if (p.get(x, y).ramp == kBrick || p.get(x, y).ramp == kStonePale || p.get(x, y).ramp == kSoot) low = y;
            const double gy = st.gy + front, foot = gy - (st.roof_z0 + st.roof_slope * (gy - st.roof_y0));
            foot_wrong += std::fabs(low + 0.5 - foot) > 1.5;
        }
        CHECK(wrong == 0, "at %d: on %d columns of the stack the band of stone is not on the front half of a circle", T, wrong);
        // (the outermost column has fallen a little already: the band there is the front of the circle half a pixel in from its edge)
        const double edge = std::sqrt(r * r - (r - 0.5) * (r - 0.5));
        CHECK(mid != none && side != none && std::fabs((mid - side) - (r - edge)) <= 1.5 && mid - side >= r / 2 - 1,
              "at %d: on its middle column the band lies %d rows lower than at its sides (radius %d)", T, mid - side, st.r);
        CHECK(foot_wrong == 0, "at %d: on %d columns the foot of the stack is not where it meets the roof", T, foot_wrong);
        // the crown's top, seen from above, is whole: a full circle round the mouth on the screen, as wide as it is deep
        int x0 = 9999, x1 = -9999, y0 = 9999, y1 = -9999;
        const double yc = st.gy - st.top;
        for (int y = static_cast<int>(yc) - st.crown - 2; y <= static_cast<int>(yc) + st.crown + 2; ++y)
            for (int x = static_cast<int>(st.x) - st.crown - 2; x <= static_cast<int>(st.x) + st.crown + 2; ++x) {
                const double ex = x + 0.5 - st.x, ey = y + 0.5 - yc;
                if (ex * ex + ey * ey > st.crown * st.crown || p.get(x, y).ramp == kAir) continue;
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            }
        CHECK(x1 - x0 == 2 * st.crown - 1 && y1 - y0 == 2 * st.crown - 1, "at %d: the top of the crown spans %d x %d pixels, not a circle of radius %d", T, x1 - x0 + 1,
              y1 - y0 + 1, st.crown);
        // its shade falls on the roof to the east and the south of its foot, and nowhere toward the light
        int shaded = 0, toward = 0;
        for (int y = ridge; y < eave; ++y)
            for (int x = 0; x < 6 * T; ++x) {
                const Ink i = p.get(x, y);
                if (i.ramp != kTin || i.tone >= 5) continue;
                ++shaded;
                toward += x < st.x - st.r;
            }
        CHECK(shaded > 4 * st.r && toward == 0, "at %d: the stack shades %d pixels of the roof, %d of them toward the light", T, shaded, toward);
    }
}
