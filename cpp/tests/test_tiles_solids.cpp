// Tile generator checks for the solids of the one projection (cpp/src/tiles/solids.hpp) and the stack of a hall:
//  * solids, in the view of what stands (tops at a half): a level circle is an ellipse twice as wide as it is deep,
//    and at height z the same ellipse moved up z rows (a disc, the top of a cylinder); a band round an upright cylinder
//    is the front half of that ellipse; the nearer part stays whatever the order the parts are drawn in; the shadow on
//    the ground follows the rule of the lines on the screen (what stands z up falls 0.4 z to the east and 0.2 z to the
//    south), in two steps; a disc open but for a ring keeps the light off only under its ring, and its shadow is a
//    ring; a box shows its top (half as deep as it is) and its south face (as high as it is), never an
//    east or west one, its faces in the bands of the light of the tones; a cylinder lying north-south shows its south
//    end as a whole circle, one lying west-east no end; a cone, a pyramid and a dome are lit on the west
//  * solids_stack: the stack of a hall at 16, 24 and 32 pixels, drawn with its hall in the view of what stands: on
//    every column of it the first band of stone below its crown lies on the front half of the ellipse of that level
//    circle, on its middle column lower than at its sides by about half its radius; its foot follows the slope of
//    the roof it stands on; the top of its crown is a whole ellipse twice as wide as it is deep (its outline on the
//    screen the back half of it); its shade falls on the roof to the east and the south of it, never toward the light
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
    // The solids in the view of what stands (standing_view: depth on the ground at a half, heights in full), anchored at
    // the front edge yf of a rectangle.
    const double yf = 72;
    const Projection V = standing_view(yf);
    // A level circle is an ellipse twice as wide as it is deep, its own mirror image across and up and down, about the
    // row of its middle; at height z it is the same ellipse moved up z rows, a disc and the top of a cylinder alike.
    for (const double r : {3.0, 5.5, 9.0, 12.5})
        for (const double cx : {40.0, 40.5}) {
            Pic ground(80, 80, 0);
            Solids(ground, V).disc(V3{cx, 60, 0}, r, [](const Surf&) { return plain(kStone); });
            const std::set<std::pair<int, int>> flat = pixels(ground, kStone);
            CHECK(!flat.empty(), "a disc of radius %.1f draws nothing", r);
            int x0 = 99, x1 = -99, y0 = 99, y1 = -99;
            for (const auto& [x, y] : flat) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            const int wide = x1 - x0 + 1, deep = y1 - y0 + 1;
            // exactly the pixels whose ground (as the view lays it out, half as deep) lies within its radius; twice as wide
            // as it is deep (but for what the pixels make of a small one), about the row of its middle
            const double mid = V.row(V3{cx, 60, 0});
            std::set<std::pair<int, int>> want;
            for (int y = 0; y < 80; ++y)
                for (int x = 0; x < 80; ++x) {
                    const V3 g = V.ground(x + 0.5, y + 0.5);
                    if ((g.x - cx) * (g.x - cx) + (g.y - 60) * (g.y - 60) <= r * r) want.insert({x, y});
                }
            CHECK(flat == want && (r < 5 || std::abs(wide - 2 * deep) <= 3) && std::fabs((y0 + y1 + 1) / 2.0 - mid) <= 1.0,
                  "a level disc of radius %.1f is %d wide and %d deep on the screen, about row %.1f (its middle is on row %.1f); %zu pixels of %zu wanted", r, wide, deep,
                  (y0 + y1 + 1) / 2.0, mid, flat.size(), want.size());
            int odd = 0;
            for (const auto& [x, y] : flat) odd += !flat.count({x0 + x1 - x, y}) + !flat.count({x, y0 + y1 - y});
            CHECK(odd == 0, "a level disc of radius %.1f is not its own mirror image (%d pixels)", r, odd);
            for (const int z : {1, 7, 20, 33}) {
                Pic up(80, 80, 0);
                Solids(up, V).disc(V3{cx, 60, static_cast<double>(z)}, r, [](const Surf&) { return plain(kStone); });
                CHECK(pixels(up, kStone) == moved(flat, 0, -z), "a disc of radius %.1f at height %d is not the disc on the ground moved up %d rows", r, z, z);
                Pic top(80, 80, 0);
                Solids(top, V).cylinder(V3{cx, 60, 0}, r, z, [](const Surf& f) { return plain(f.face == Face::top ? kStone : kBrick); });
                CHECK(pixels(top, kStone) == moved(flat, 0, -z), "the top of a cylinder of radius %.1f, %d high, is not the ellipse on the ground moved up", r, z);
            }
        }

    // A band round an upright cylinder is the front half of that ellipse: on every column the band lies where the front
    // of the level circle at its height shows, lowest in the middle; at the sides it has risen by nearly half the radius.
    for (const double r : {4.0, 7.0, 9.0, 14.0}) {
        Pic p(80, 120, 0);
        const double cx = 40, cy = 90, zb = 30;
        const Projection W = standing_view(110);
        Solids(p, W).cylinder(V3{cx, cy, 0}, r, 60, [&](const Surf& f) { return plain(f.face == Face::side && f.p.z >= zb && f.p.z < zb + 1 ? kStonePale : kBrick); });
        int wrong = 0, mid = -1, side = -1;
        for (int x = static_cast<int>(cx - r); x < static_cast<int>(cx + r); ++x) {
            const double dx = x + 0.5 - cx;
            if (std::fabs(dx) >= r) continue;
            int row = -1;
            for (int y = 0; y < 120 && row < 0; ++y)
                if (p.get(x, y).ramp == kStonePale) row = y;
            const double want = W.row(V3{x + 0.5, cy + std::sqrt(r * r - dx * dx), zb + 0.5});  // the middle of the band's row on the screen
            wrong += row < 0 || std::fabs(row + 0.5 - want) > 1.0;
            if (std::fabs(dx) < 1) mid = row;
            if (x == static_cast<int>(cx - r)) side = row;
        }
        CHECK(wrong == 0, "radius %.1f: on %d columns the band round the cylinder is not on the front half of the ellipse at its height", r, wrong);
        const double edge = std::sqrt(r * r - (r - 0.5) * (r - 0.5));  // what the outermost column has come forward already
        const double fall = W.rows_back(r - edge);
        CHECK(mid - side >= std::floor(fall) - 1 && mid - side <= std::ceil(fall) + 1, "radius %.1f: the band lies %d rows lower in the middle than at its side (%.1f wanted)",
              r, mid - side, fall);
    }

    // The nearer part stays, whatever the order the parts are drawn in: a crate before a barrel and a post behind both.
    {
        const Projection W = standing_view(80);
        const auto scene = [&](int order) {
            Pic p(64, 96, 8);
            Solids so(p, W);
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
        Solids so(p, W);
        so.box(V3{10, 40, 0}, V3{36, 66, 26}, [](const Surf&) { return plain(kBoard); });
        so.revolve(V3{36, 62, 0}, 20, [](double) { return 7.0; }, [](const Surf&) { return plain(kWood); });
        const int row = static_cast<int>(W.row(V3{0, 66, 10}));  // a row of the crate's front, 10 up
        CHECK(p.get(35, row).ramp == kWood && p.get(14, row).ramp == kBoard, "the nearer barrel does not hide the crate");
    }

    // The shadow on the ground follows the rule of the lines on the screen: what stands z up falls 0.4 z to the east and
    // 0.2 z to the south of its foot, in two steps (a core and a fringe), and nothing falls toward the light.
    for (const int h : {20, 40, 72}) {
        Pic p(40, 40, 64);
        Solids so(p, standing_view(30));
        const double fx = 10.5, fy = 20.5, foot = so.view().row(V3{fx, fy, 0});
        so.cylinder(V3{fx, fy, 0}, 1.2, h, [](const Surf&) { return plain(kIron); });
        so.shadow(0, so.count(), kThingShade, kThingShade2);
        const std::set<std::pair<int, int>> core = pixels(p, kThingShade), fringe = pixels(p, kThingShade2);
        CHECK(!core.empty() && !fringe.empty(), "a post %d high casts no shadow in two steps", h);
        int far_x = -999, far_y = -999, toward = 0;
        for (const auto& [x, y] : core) {
            if (x > far_x) far_x = x, far_y = y;
            toward += x < static_cast<int>(fx) - 2 || y < static_cast<int>(foot) - 2;
        }
        const double ex = fx + kShadowEast * h, ey = foot + kShadowSouth * h;
        CHECK(std::fabs(far_x + 0.5 - ex) <= 1.5 && std::fabs(far_y + 0.5 - ey) <= 1.5, "a post %d high: its shadow ends at %d, %d, not at %.1f, %.1f", h, far_x, far_y, ex, ey);
        CHECK(toward == 0, "a post %d high: %d pixels of its shadow fall toward the light", h, toward);
        // the shadow of the light: a point of the ground that the post keeps from it, and one beside its shadow that it does not
        const V3 behind = so.view().ground(fx + 0.2 * h, foot + 0.1 * h);
        CHECK(!so.lit(behind) && so.lit(V3{fx - 3, fy + 4, 0}), "a post %d high: the light is not kept off the ground behind it", h);
    }

    // A disc open but for a ring (the ring rail round the top of a tank) keeps the light off only under its ring: a point
    // under its open middle is lit, one under the ring is not; its shadow on the ground is a ring, the ground in its
    // middle lit.
    {
        Pic p(80, 80, 0);
        Solids so(p, standing_view(70));
        const V3 c{40, 40, 30};
        const auto in_ring = [=](double u, double v) { return u * u + v * v >= 12.0 * 12.0 && u * u + v * v <= 14.0 * 14.0; };
        const int ring = so.disc(c, 14, [=](const Surf& f) { return in_ring(f.u, f.v) ? plain(kIron) : Paint{kAir, 0}; });
        so.open(ring, [=](const V3& q) { return !in_ring(q.x - c.x, q.y - c.y); });
        // (the light comes 0.4 of the height from the west and as much from the north on the ground: 10 under the disc,
        // a ray toward it crosses the disc 4 to the west and 4 to the north)
        const bool middle = so.lit(V3{c.x + 4, c.y + 4, 20}), under_ring = so.lit(V3{c.x + 13 + 4, c.y + 4, 20});
        so.shadow(0, so.count(), kThingShade, kThingShade2);
        // on the ground, the shadow of the disc's middle and of its ring to the east of it, 30 down: 12 to the east, 12 south
        const V3 g_middle{c.x + 12, c.y + 12, 0}, g_ring{c.x + 13 + 12, c.y + 12, 0};
        const Projection& V = so.view();
        const uint8_t at_middle = p.get(static_cast<int>(g_middle.x), static_cast<int>(V.row(g_middle))).ramp;
        const uint8_t at_ring = p.get(static_cast<int>(g_ring.x), static_cast<int>(V.row(g_ring))).ramp;
        CHECK(middle && !under_ring && at_middle == kAir && at_ring == kThingShade,
              "a disc open but for its ring: lit under its middle %d, under its ring %d; on the ground its middle shows %d, its ring %d", middle, under_ring, at_middle, at_ring);
    }

    // A cylinder that lies from north to south shows its south end as a whole circle (it faces the viewer: a circle in
    // every view); one that lies from west to east shows no end at all (its ends face east and west).
    for (const double r : {4.0, 7.5, 11.0}) {
        Pic p(80, 80, 0);
        Solids so(p, standing_view(70));
        so.lying(V3{40, 30, 20}, V3{40, 64, 20}, r, [](const Surf& f) { return plain(f.face == Face::south ? kStone : kBrick); });
        const std::set<std::pair<int, int>> end = pixels(p, kStone);
        int x0 = 99, x1 = -99, y0 = 99, y1 = -99, odd = 0;
        for (const auto& [x, y] : end) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        for (const auto& [x, y] : end) odd += !end.count({x0 + x1 - x, y}) + !end.count({x, y0 + y1 - y});
        const double area = static_cast<double>(end.size()), want = detmath::kPi * r * r, middle = so.view().row(V3{40, 64, 20});
        CHECK(odd == 0 && std::abs((x1 - x0) - (y1 - y0)) <= 1 && std::fabs(area - want) < 0.15 * want + 4 && std::fabs((y0 + y1 + 1) * 0.5 - middle) <= 0.5,
              "radius %.1f: the south end of a cylinder lying north-south is not a whole circle round its axis (%zu pixels, %d x %d)", r, end.size(), x1 - x0 + 1,
              y1 - y0 + 1);
        Pic q(80, 80, 0);
        std::set<int> faces;
        Solids(q, standing_view(70)).lying(V3{20, 40, 20}, V3{60, 40, 20}, r, [&](const Surf& f) {
            faces.insert(static_cast<int>(f.face));
            return plain(kBrick);
        });
        CHECK(faces == std::set<int>({static_cast<int>(Face::side)}), "radius %.1f: a cylinder lying west to east shows its ends", r);
    }
    // A cone, a pyramid and a dome: they reach as high on the screen as their tips, and are lit on the west, in shade on
    // the east.
    for (int shape = 0; shape < 3; ++shape) {
        Pic p(80, 80, 0);
        Solids so(p, standing_view(60));
        const auto skin = [](const Surf& f) { return Paint{kStone, f.band}; };
        if (shape == 0) so.cone(V3{40, 50, 0}, 12, 24, skin);
        else if (shape == 1) so.pyramid(V3{40, 50, 0}, 12, 12, 24, skin);
        else so.dome(V3{40, 50, 0}, 12, 9, skin);
        int top = 99;
        for (const auto& [x, y] : pixels(p, kStone)) top = std::min(top, y);
        const double foot = so.view().row(V3{40, 50, 0});
        const int high = shape == 2 ? 9 : 24, at = static_cast<int>(foot) - high / 3, west = p.get(32, at).tone, east = p.get(47, at).tone;
        // (its tip lies high rows up, a point at the corner of a pixel, so the row under it may be the first drawn; the back
        // of a dome rises higher on the screen than its tip, never by more than half its radius)
        CHECK(top <= foot - high + 1 && top >= foot - high - 7 && west > east, "shape %d: its top on row %d; west tone %d, east tone %d", shape, top, west, east);
    }

    // A box shows its top and its south face, never a face that looks east or west; the top is lit, the front darker (by
    // the light of the tones: the front a tone lighter than a face that looks east would be).
    {
        Pic p(64, 64, 0);
        Solids so(p, standing_view(56));
        std::set<int> faces;
        so.box(V3{20, 30, 0}, V3{40, 50, 16}, [&](const Surf& f) {
            faces.insert(static_cast<int>(f.face));
            return Paint{kStone, f.band};
        });
        CHECK(faces == std::set<int>({static_cast<int>(Face::top), static_cast<int>(Face::south)}), "a box shows %zu kinds of face", faces.size());
        CHECK(light_band(V3{0, 0, 1}) == 7 && light_band(V3{0, 1, 0}) == 4 && light_band(V3{1, 0, 0}) == 3 && light_band(V3{-1, 0, 0}) == 6,
              "the bands of the faces: up %d, south %d, east %d, west %d", light_band(V3{0, 0, 1}), light_band(V3{0, 1, 0}), light_band(V3{1, 0, 0}),
              light_band(V3{-1, 0, 0}));
        // on the screen its top is half as many rows as it is deep, its front as many as it is high
        int top = 0, front = 0;
        for (int y = 0; y < 64; ++y) {
            const Ink i = p.get(30, y);
            top += i.ramp == kStone && i.tone == light_band(V3{0, 0, 1});
            front += i.ramp == kStone && i.tone == light_band(V3{0, 1, 0});
        }
        CHECK(top == 10 && front == 16, "a box 20 deep and 16 high shows %d rows of top and %d of front on its middle column", top, front);
    }
}

TEST_SUITE(solids_stack) {
    for (const int T : {16, 24, 32}) {
        const Scale S{T};
        // a hall of brick with its gable along the front, under tin (whose ridges repeat every four columns), new
        for (uint64_t seed = 1; seed <= 3; ++seed) {
            Building b;
            b.kind = "hall", b.x = 1, b.y = 1, b.w = 7, b.h = 7, b.storeys = 0, b.wall = 0, b.roof = 0, b.shape = 0, b.paint = 0, b.smoke = 0;
            b.seed = seed * 101 + 7;
            const Building s = settled(b, 3);
            const HallPlan P = plan_hall(s);
            const HallPlan::Stack& st = P.stack;
            Pic p(T * s.w, T * s.h, S.px(kBuildingReach));
            draw_hall_checked(S, p, s, Tint{0, 3}, 0, 0, true);
            const Projection V = standing_view(T * s.h);
            const double cx = st.x * T, cy = st.y * T, r = st.r * T, crown = st.crown * T, top = st.top * T, neck = top - st.crown_h * T;
            const auto roof_z = [&](double x, double y) { return (st.pz + st.sx * (x / T - st.px) + st.sy * (y / T - st.py)) * T; };
            const auto stack_ink = [&](int x, int y) {
                const uint8_t k = p.get(x, y).ramp;
                return k == kBrick || k == kStonePale || k == kSoot;
            };
            // the shaft: on each column the first band of stone below the crown, where the front of the level circle of
            // the band's top shows
            const int band = S.px(24), stone = S.px(4);
            const double band_top = neck - (band - stone);
            const int none = -1 << 20;
            int wrong = 0, mid = none, side = none, foot_wrong = 0, outline_wrong = 0;
            for (int x = static_cast<int>(std::floor(cx - r)); x <= static_cast<int>(std::ceil(cx + r)); ++x) {
                const double dx = x + 0.5 - cx;
                if (std::fabs(dx) >= r) continue;
                const double front = std::sqrt(r * r - dx * dx);
                const int below = static_cast<int>(std::ceil(V.row(V3{0, cy + std::sqrt(std::max(0.0, crown * crown - dx * dx)), neck}))) + 1;
                int row = none;
                for (int y = below; y < below + 4 * band && row == none; ++y)
                    if (p.get(x, y).ramp == kStonePale) row = y;
                const double want = V.row(V3{x + 0.5, cy + front, band_top});
                wrong += row == none || std::fabs(row + 0.5 - want) > 1.0;
                if (std::fabs(dx) < 1) mid = row;
                if (side == none) side = row;  // (the first column of the shaft, from the west)
                // its foot: the lowest row of the stack on the column is where the front of its base meets the slope
                int low = none;
                for (int y = below; y < below + 8 * band; ++y) {
                    if (!stack_ink(x, y)) break;
                    low = y;
                }
                const double gy = cy + front, foot = V.row(V3{x + 0.5, gy, roof_z(x + 0.5, gy)});
                foot_wrong += low == none || std::fabs(low + 0.5 - foot) > 1.5;
            }
            CHECK(wrong == 0, "at %d, seed %d: on %d columns of the stack the band of stone is not on the front half of the ellipse of its level circle", T,
                  static_cast<int>(seed), wrong);
            const double edge = std::sqrt(r * r - (r - 0.5) * (r - 0.5)), fall = V.rows_back(r - edge);
            CHECK(mid != none && side != none && std::fabs((mid - side) - fall) <= 1.5 && mid - side >= std::floor(fall) - 1,
                  "at %d, seed %d: on its middle column the band lies %d rows lower than at its sides (%.1f wanted: half the radius)", T, static_cast<int>(seed), mid - side, fall);
            CHECK(foot_wrong == 0, "at %d, seed %d: on %d columns the foot of the stack is not where it meets the roof", T, static_cast<int>(seed), foot_wrong);
            // the top of its crown, seen from above: a whole ellipse twice as wide as it is deep; its outline on the screen
            // the back half of that ellipse
            for (int x = static_cast<int>(std::floor(cx - crown)) + 1; x < static_cast<int>(std::ceil(cx + crown)) - 1; ++x) {
                const double dx = x + 0.5 - cx;
                if (std::fabs(dx) >= crown - 0.5) continue;
                int first = none;
                for (int y = -p.M; y < p.c.h - p.M && first == none; ++y)
                    if (stack_ink(x, y)) first = y;
                const double want = V.row(V3{x + 0.5, cy - std::sqrt(crown * crown - dx * dx), top});
                outline_wrong += first == none || std::fabs(first + 0.5 - want) > 1.0;
            }
            int x0 = 1 << 20, x1 = -(1 << 20), y0 = 1 << 20, y1 = -(1 << 20);
            const double yc = V.row(V3{cx, cy, top});
            for (int y = static_cast<int>(yc - crown) - 2; y <= static_cast<int>(yc + crown) + 2; ++y)
                for (int x = static_cast<int>(cx - crown) - 2; x <= static_cast<int>(cx + crown) + 2; ++x) {
                    const V3 g = V.ground(x + 0.5, y + 0.5 + top);  // (the point of the plane of the crown's top on this pixel)
                    const double ex = g.x - cx, ey = g.y - cy;
                    if (ex * ex + ey * ey > crown * crown || !stack_ink(x, y)) continue;
                    x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            CHECK(outline_wrong == 0 && std::abs((x1 - x0 + 1) - 2 * static_cast<int>(std::lround(crown))) <= 1 && std::abs((y1 - y0 + 1) - static_cast<int>(std::lround(crown))) <= 1,
                  "at %d, seed %d: the top of the crown spans %d x %d pixels (an ellipse of %.0f x %.0f wanted), %d columns of its outline off", T, static_cast<int>(seed),
                  x1 - x0 + 1, y1 - y0 + 1, 2 * crown, crown, outline_wrong);
            // its shade on the roof: on the slope round its foot, pixels darker than the pixels of their row four, eight or
            // twelve columns away that see the light (the tin's ridges repeat every four columns): east of it and south, by
            // the light of the view, and none toward the light
            int shaded = 0, toward = 0;
            const int foot_row = static_cast<int>(V.row(V3{cx, cy + r, roof_z(cx, cy + r)}));
            for (int y = foot_row - S.px(10); y < foot_row + S.px(30); ++y)
                for (int x = static_cast<int>(cx - r) - S.px(16); x < static_cast<int>(cx + r) + S.px(40); ++x) {
                    const Ink k = p.get(x, y);
                    if (k.ramp != kTin) continue;
                    int lighter = 0;
                    for (const int d : {-12, -8, -4, 4, 8, 12}) {
                        const Ink o = p.get(x + d, y);
                        lighter = std::max(lighter, o.ramp == kTin ? o.tone - k.tone : 0);
                    }
                    if (lighter < 2) continue;
                    ++shaded;
                    // (the light comes from the north-west: nothing west of the stack is in its shade; north of it is the ridge,
                    // its cap and the slope that faces away)
                    toward += x < cx - r - 1;
                }
            CHECK(shaded > 2 * st.r * T && toward == 0, "at %d, seed %d: the stack shades %d pixels of the roof, %d of them toward the light", T, static_cast<int>(seed), shaded,
                  toward);
        }
    }
}
