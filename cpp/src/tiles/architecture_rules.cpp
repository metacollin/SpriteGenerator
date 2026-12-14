// Tile generator: the rules that a house keeps in every architecture, and
// the trial of an architecture on the houses it builds (see architecture.hpp
// and architecture_internal.hpp). The rules are worked out anew from a plan,
// apart from the code that lays the plan out (buildings_house.cpp): the
// checks of houses assert them, and the generator of architectures tries
// what it makes on them.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "architecture_internal.hpp"
#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/sheets.hpp"

namespace spritegen::tiles {

namespace building_detail {

namespace {

const char* const kRoles[] = {"main block", "wing", "wing behind", "annex", "porch", "tower"};

std::string num(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.3f", v);
    return buf;
}

// (the cap on a ridge rises so far above it)
const double kCap = kHouseCapR - kHouseCapSink;

// The top of a volume's roof: the end of its ridge that reaches highest on the screen (the point of a tower's).
V3 roof_top(const HousePlan::Volume& v) {
    const double t = v.thick, p = v.pitch, back = v.y0 - v.over, middle = (v.y0 + v.y1) / 2;
    switch (v.top) {
        case HousePlan::gable_x: return {v.x0, middle, v.zw + t + p * (v.y1 - v.y0) / 2 + kCap};
        case HousePlan::hip: return {(v.x0 + v.x1) / 2, middle, v.zw + t + p * std::min(v.x1 - v.x0, v.y1 - v.y0) / 2 + kCap};
        case HousePlan::gable_y: return {(v.x0 + v.x1) / 2, back, v.zw + t + p * (v.x1 - v.x0) / 2 + kCap};
        case HousePlan::lean_e: return {v.x0, back, v.zw + t};
        case HousePlan::lean_w: return {v.x1, back, v.zw + t};
        default: return {(v.x0 + v.x1) / 2, middle, v.zw + t + p * (v.x1 - v.x0) / 2 + (v.top == HousePlan::pyramid ? kCap : 0.0)};
    }
}

bool overlap(const HousePlan::Volume& a, const HousePlan::Volume& b) {
    return a.x0 < b.x1 - 1e-9 && b.x0 < a.x1 - 1e-9 && a.y0 < b.y1 - 1e-9 && b.y0 < a.y1 - 1e-9;
}

}  // namespace

double house_screen_top(const HousePlan::Volume& v, int h) {
    const Projection view = standing_view(h);
    const double ze = v.zw + v.thick - v.pitch * v.over, back = v.y0 - v.over;
    double top = std::min(view.row(V3{v.x0 - v.over, back, ze}), view.row(V3{v.x1 + v.over, back, ze}));
    return std::min(top, view.row(roof_top(v)));
}

double house_east_reach(const HousePlan::Volume& v) {
    // (what stands so many rows up casts its shadow 0.4 of them to the east: see solids.hpp)
    const double east = 0.4, X1 = v.x1 + v.over, ze = v.zw + v.thick - v.pitch * v.over, zr = roof_top(v).z;
    switch (v.top) {
        case HousePlan::gable_x: return X1 + east * zr;
        case HousePlan::hip: return std::max(X1 + east * ze, X1 - (std::min(v.x1 - v.x0, v.y1 - v.y0) + 2 * v.over) / 2 + east * zr);
        case HousePlan::lean_e: return std::max(v.x0 + east * zr, X1 + east * (v.zw + v.thick - v.pitch * (v.x1 - v.x0 + v.over)));
        case HousePlan::lean_w: return v.x1 + east * zr;
        default: return std::max((v.x0 + v.x1) / 2 + east * zr, X1 + east * ze);
    }
}

double house_south_reach(const HousePlan::Volume& v, int h) {
    // (what stands so many rows up casts its shadow 0.2 of them to the south: see solids.hpp)
    const Projection view = standing_view(h);
    const auto row = [&](double y, double z) { return view.row(V3{0, y, 0}) + 0.2 * z; };
    const double Y1 = v.y1 + v.over, ze = v.zw + v.thick - v.pitch * v.over, zr = roof_top(v).z;
    switch (v.top) {
        case HousePlan::gable_x: return std::max(row(Y1, ze), row((v.y0 + v.y1) / 2, zr));
        case HousePlan::hip: return std::max(row(Y1, ze), row(Y1 - (std::min(v.x1 - v.x0, v.y1 - v.y0) + 2 * v.over) / 2, zr));
        case HousePlan::gable_y:
        case HousePlan::lean_e:
        case HousePlan::lean_w: return row(Y1, zr);
        default: return std::max(row(Y1, ze), row((v.y0 + v.y1) / 2, zr));
    }
}

std::string house_volumes_broken(const Building& s, const HousePlan& P) {
    const ArchitectureRecord& A = architecture_record(P.architecture);
    if (P.volumes.empty() || P.volumes[0].role != HousePlan::main) return "the first volume is not the main block";
    if (P.plan != s.plan || static_cast<int>(P.parts.size()) != s.adds)
        return "settled as plan " + std::to_string(s.plan) + " with " + std::to_string(s.adds) + " more parts, it is laid out as plan " + std::to_string(P.plan) + " with " +
               std::to_string(P.parts.size());
    // every volume under a roof, inside the rectangle on the ground and on the screen (the ground under the rectangle,
    // in the view of houses: from its top row's to its front edge); its shadow within the reach to the east
    const Projection view = standing_view(s.h);
    const double back = view.ground(0, 0).y, front = view.ground(0, s.h).y;
    const double reach = s.w + kBuildingReach / 32.0;
    for (const HousePlan::Volume& v : P.volumes) {
        const std::string name = std::string("a ") + kRoles[v.role] + " (" + num(v.x0) + ".." + num(v.x1) + " x " + num(v.y0) + ".." + num(v.y1) + ")";
        if (v.top > HousePlan::pyramid) return name + " has no roof";
        if (!(v.x1 > v.x0 && v.y1 > v.y0 && v.zw > 0)) return name + " has no size";
        const double top = house_screen_top(v, s.h);
        if (!(v.x0 - v.over >= -1e-9 && v.x1 + v.over <= s.w + 1e-9 && v.y0 >= back - 1e-9 && v.y1 <= front + 1e-9 && top >= -1e-9))
            return name + " is not inside the rectangle, on the ground or on the screen (its top on row " + num(top) + ")";
        if (house_east_reach(v) > reach + 1e-9) return "the shadow of " + name + " reaches " + num(house_east_reach(v) - s.w) + " east of the rectangle, beyond the reach";
        if (house_south_reach(v, s.h) > s.h + kBuildingReach / 32.0 + 1e-9)
            return "the shadow of " + name + " reaches " + num(house_south_reach(v, s.h) - s.h) + " south of the rectangle, beyond the reach";
    }
    // a wing behind shows well above the main roof (so that it reads as a wing, not as a small peak)
    for (const HousePlan::Volume& v : P.volumes)
        if (v.role == HousePlan::behind && house_screen_top(v, s.h) > house_screen_top(P.volumes[0], s.h) - kHouseBehindShows + 1e-9)
            return "a wing behind does not show above the main roof (its top on row " + num(house_screen_top(v, s.h)) + ", the main roof's on " +
                   num(house_screen_top(P.volumes[0], s.h)) + ")";
    // no volume overlaps another but where a part joins the main block, or a porch the front it stands before
    for (std::size_t a = 0; a < P.volumes.size(); ++a)
        for (std::size_t c = a + 1; c < P.volumes.size(); ++c) {
            const HousePlan::Volume &va = P.volumes[a], &vc = P.volumes[c];
            if (!overlap(va, vc)) continue;
            const bool joins = (a == 0 && (vc.role == HousePlan::wing || vc.role == HousePlan::behind || vc.role == HousePlan::tower || vc.role == HousePlan::porch)) ||
                               (vc.role == HousePlan::porch && va.role == HousePlan::wing);
            if (!joins) return std::string("a ") + kRoles[va.role] + " and a " + kRoles[vc.role] + " overlap";
        }
    // the top of every chimney on the screen (its back, half its depth behind its middle), its shadow within the reach
    for (const HousePlan::Chimney& c : P.chimneys) {
        if (view.row(V3{c.x, c.y - A.chimney.d / 2, c.top}) < -0.5 - 1e-9) return "the top of a chimney (at " + num(c.x) + ", " + num(c.top) + " high) is above the screen";
        if (c.x + A.chimney.w / 2 + 0.4 * c.top > reach + 1e-9) return "the shadow of a chimney reaches beyond the reach to the east";
        if (view.row(V3{c.x, c.y + A.chimney.d / 2, 0}) + 0.2 * c.top > s.h + kBuildingReach / 32.0 + 1e-9) return "the shadow of a chimney reaches beyond the reach to the south";
    }
    return "";
}

std::string house_door_broken(const Building& s, const HousePlan& P, uint64_t map_seed) {
    const ArchitectureRecord& A = architecture_record(P.architecture);
    // one door, first, on the street side of the main block or of a wing; nothing between it and the street
    const std::vector<BuildingOpening> open = building_openings(s, map_seed);
    int doors = 0;
    for (const BuildingOpening& o : open) doors += o.door;
    if (doors != 1 || !open[0].door) return std::to_string(doors) + " doors, and the first opening is " + (open.empty() || !open[0].door ? "not one" : "a door");
    if (P.fronts.empty() || !P.fronts[0].door) return "the first front has no door";
    const HousePlan::Volume& dv = P.volumes[static_cast<std::size_t>(P.fronts[0].volume)];
    if (dv.role != HousePlan::main && dv.role != HousePlan::wing) return std::string("the door is in a ") + kRoles[dv.role];
    // (the foot of its front on the screen, in the view of houses)
    const double foot_row = standing_view(s.h).row(V3{0, dv.y1, 0});
    if (open[0].y1 != 32 * s.y + static_cast<int>(std::lround(foot_row * 32)) || std::abs((open[0].x0 + open[0].x1) / 2 - 32 * s.x - static_cast<int>(std::lround(P.door * 32))) > 1)
        return "the door does not stand on the foot of its front";
    if (open[0].y0 >= open[0].y1 || open[0].x0 >= open[0].x1) return "the door has no size";
    const double half = A.house.door_w / 2;
    int between = 0;
    for (const HousePlan::Volume& v : P.volumes)
        if (v.role != HousePlan::porch && &v != &dv && v.x0 < P.door + half && P.door - half < v.x1 && v.y1 > dv.y1 + 1e-9) ++between;
    if (between > 0) return std::to_string(between) + " volumes stand between the door and the street";
    // the door within its front, the windows clear of it
    if (P.door - half < dv.x0 - 1e-9 || P.door + half > dv.x1 + 1e-9) return "the door is not within its front";
    return "";
}

std::string house_mirror_broken(const HousePlan& P) {
    const ArchitectureRecord& A = architecture_record(P.architecture);
    // every front: its places mirrored about its middle or its door, inside its span with the wall they keep clear (a
    // tower's one place: its slit, with an eighth of wall either side)
    for (const HousePlan::Front& f : P.fronts) {
        const std::size_t n = f.slot.size();
        bool mirrored = f.low.size() == n && f.high.size() == n;
        // (about a door that is set to one side, the places fill the wall either side of it: one of them on the door)
        const bool about_aside = P.aside && !P.fronts.empty() && f.volume == P.fronts[0].volume && std::fabs(f.axis - P.door) < 1e-9;
        if (about_aside) {
            bool on_door = n == 0;
            for (std::size_t i = 0; i < n; ++i) on_door = on_door || std::fabs(f.slot[i] - P.door) < 1e-9;
            mirrored = mirrored && on_door;
        }
        for (std::size_t i = 0; mirrored && !about_aside && i < n; ++i)
            mirrored = std::fabs(f.slot[i] + f.slot[n - 1 - i] - 2 * f.axis) < 1e-9 && f.low[i] == f.low[n - 1 - i] && f.high[i] == f.high[n - 1 - i];
        const double clear = P.volumes[static_cast<std::size_t>(f.volume)].role == HousePlan::tower ? A.tower.slit_w / 2 + 0.125 : A.house.clear;
        const bool inside = n == 0 || (f.slot.front() - clear >= f.x0 - 1e-9 && f.slot.back() + clear <= f.x1 + 1e-9);
        if (!mirrored || !inside)
            return std::string("a front of a ") + kRoles[P.volumes[static_cast<std::size_t>(f.volume)].role] + " (" + std::to_string(n) + " places about " + num(f.axis) +
                   ") is not its own mirror image, or not inside its span";
        for (std::size_t i = 1; i < n; ++i)
            if (f.slot[i] - f.slot[i - 1] < A.house.bay - 1e-9) return "two places for windows are nearer than a bay";
    }
    if (!P.symmetric) return "";
    // a house that is its own mirror image: its volumes and fronts in mirrored pairs about its axis
    int unpaired = 0;
    for (const HousePlan::Volume& v : P.volumes) {
        const int m = v.mirror;
        if (m < 0 || m >= static_cast<int>(P.volumes.size())) {
            ++unpaired;
            continue;
        }
        const HousePlan::Volume& o = P.volumes[static_cast<std::size_t>(m)];
        // (a lean-to falling west is the mirror image of one falling east)
        const int top = v.top == HousePlan::lean_e ? HousePlan::lean_w : (v.top == HousePlan::lean_w ? HousePlan::lean_e : v.top);
        unpaired += std::fabs(v.x0 + o.x1 - 2 * P.axis) > 1e-9 || std::fabs(v.x1 + o.x0 - 2 * P.axis) > 1e-9 || v.y0 != o.y0 || v.y1 != o.y1 || v.zw != o.zw || top != o.top ||
                    v.wall != o.wall || v.roof != o.roof;
    }
    for (const HousePlan::Front& f : P.fronts) {
        const int m = f.mirror;
        if (m < 0 || m >= static_cast<int>(P.fronts.size())) {
            ++unpaired;
            continue;
        }
        const HousePlan::Front& o = P.fronts[static_cast<std::size_t>(m)];
        const std::size_t n = f.slot.size();
        bool same = o.slot.size() == n;
        for (std::size_t i = 0; same && i < n; ++i)
            same = std::fabs(f.slot[i] + o.slot[n - 1 - i] - 2 * P.axis) < 1e-9 && f.low[i] == o.low[n - 1 - i] && f.high[i] == o.high[n - 1 - i];
        unpaired += !same;
    }
    if (unpaired > 0) return std::to_string(unpaired) + " volumes or fronts of a house that is its own mirror image are without their mirror image";
    return "";
}

std::string house_lights_broken(const HousePlan& P) {
    if (P.pairs) return "";  // (a house that lets pairs stand)
    // the rows of windows: those of one floor of the fronts that stand on one line
    struct Lit {
        double x;
        int front;
    };
    std::vector<std::pair<std::pair<long, int>, Lit>> lit;
    for (std::size_t k = 0; k < P.fronts.size(); ++k) {
        const HousePlan::Front& f = P.fronts[k];
        const HousePlan::Volume& fv = P.volumes[static_cast<std::size_t>(f.volume)];
        const long foot = std::lround(fv.y1 * 64);
        const int tower = fv.role == HousePlan::tower ? 3 : 0;
        for (std::size_t i = 0; i < f.slot.size(); ++i) {
            if (f.low[i] && f.lit_low[i]) lit.push_back({{foot, tower}, {f.slot[i], static_cast<int>(k)}});
            if (f.high[i] && f.lit_high[i]) lit.push_back({{foot, tower + 1}, {f.slot[i], static_cast<int>(k)}});
        }
        if (f.gable && f.gable_lit) lit.push_back({{foot, 2}, {(fv.x0 + fv.x1) / 2, static_cast<int>(k)}});
    }
    // the dormers, a row of their own (their front: -1, about the middle of the row)
    for (const HousePlan::Dormer& d : P.dormers)
        if (d.lit) lit.push_back({{std::lround(d.y1 * 64 + d.foot * 4096), 5}, {(d.x0 + d.x1) / 2, -1}});
    const double dormers_axis = P.dormers.empty() ? 0.0 : (P.dormers.front().x0 + P.dormers.back().x1) / 2;
    for (std::size_t a = 0; a < lit.size(); ++a) {
        int in_row = 0;
        std::size_t other = a;
        for (std::size_t c = 0; c < lit.size(); ++c)
            if (lit[c].first == lit[a].first) ++in_row, other = c != a ? c : other;
        if (in_row != 2 || other < a) continue;
        const double sum = lit[a].second.x + lit[other].second.x;
        const bool about_door = std::fabs(sum - 2 * P.door) < 1e-9;
        const int fa = lit[a].second.front;
        const double axis = fa < 0 ? dormers_axis : P.fronts[static_cast<std::size_t>(fa)].axis;
        const bool about_front = fa == lit[other].second.front && std::fabs(sum - 2 * axis) < 1e-9;
        if (about_door || about_front) return std::string("two lit windows alone in a row, mirror images about the ") + (about_door ? "door" : "middle of their front");
    }
    return "";
}

int house_lit_windows(const HousePlan& P) {
    int any = 0;
    for (const HousePlan::Front& f : P.fronts) {
        for (std::size_t i = 0; i < f.slot.size(); ++i) any += (f.low[i] && f.lit_low[i]) + (f.high[i] && f.lit_high[i]);
        any += f.gable && f.gable_lit;
    }
    for (const HousePlan::Dormer& d : P.dormers) any += d.lit;
    return any;
}

std::string house_dormers_broken(const HousePlan& P) {
    const std::size_t n = P.dormers.size();
    if (n == 0) return "";
    const HousePlan::Volume& m = P.volumes[0];
    // one, or three and more (two, where the house lets pairs stand), no more than its architecture has in a row, on a
    // roof that takes them; in a row at one height, as far apart, about the axis of their front
    const ArchitectureRecord& A = architecture_record(P.architecture);
    bool ok = (n != 2 || P.pairs) && static_cast<double>(n) <= A.dormer.most && (m.top == HousePlan::gable_x || m.top == HousePlan::hip) && m.roof != 3;
    const double axis = P.symmetric ? P.axis : (P.fronts[0].volume == 0 ? P.fronts[0].axis : -1);
    const double mid = (P.dormers.front().x0 + P.dormers.back().x1) / 2;
    if (axis >= 0) ok = ok && std::fabs(mid - axis) < 1e-9;
    for (std::size_t i = 0; i < n; ++i) {
        const HousePlan::Dormer& d = P.dormers[i];
        ok = ok && d.y1 == P.dormers[0].y1 && d.foot == P.dormers[0].foot && d.zw == P.dormers[0].zw;
        if (i > 0) ok = ok && std::fabs((d.x0 - P.dormers[i - 1].x0) - (P.dormers[1].x0 - P.dormers[0].x0)) < 1e-9 && d.x0 > P.dormers[i - 1].x1;
        // within the south slope of the main roof, its ridge under the main ridge
        const double ov = m.over, ridge = d.zw + m.thick + m.pitch * (d.x1 - d.x0) / 2;
        const double main_ridge = m.zw + m.thick + m.pitch * (m.top == HousePlan::hip ? std::min(m.x1 - m.x0, m.y1 - m.y0) : m.y1 - m.y0) / 2;
        ok = ok && d.x0 - ov >= m.x0 - 1e-9 && d.x1 + ov <= m.x1 + 1e-9 && d.y1 < m.y1 && d.y0 > m.y0 && ridge <= main_ridge - 0.25 + 1e-9;
        if (m.top == HousePlan::hip) {
            // (inside the hips: at the height of its ridge the south slope spans as far in from either end as it is from the eaves)
            const double in = (ridge - (m.zw + m.thick - m.pitch * ov)) / m.pitch;
            ok = ok && d.x0 - ov >= m.x0 - ov + in - 1e-9 && d.x1 + ov <= m.x1 + ov - in + 1e-9;
        }
        // clear of the wings and the towers
        for (const HousePlan::Volume& o : P.volumes)
            if (o.role == HousePlan::wing || o.role == HousePlan::tower) ok = ok && (d.x1 + ov <= o.x0 - ov || d.x0 - ov >= o.x1 + ov);
        // on a house that is its own mirror image, in mirrored pairs
        if (P.symmetric) {
            const HousePlan::Dormer& e = P.dormers[n - 1 - i];
            ok = ok && d.mirror == static_cast<int>(n - 1 - i) && std::fabs(d.x0 + e.x1 - 2 * P.axis) < 1e-9;
        }
    }
    return ok ? "" : std::to_string(n) + " dormers out of their rule";
}

std::string house_rule_broken(const Building& s, uint64_t map_seed) {
    const HousePlan P = plan_house(s);
    std::string why = house_volumes_broken(s, P);
    if (why.empty()) why = house_door_broken(s, P, map_seed);
    if (why.empty()) why = house_mirror_broken(P);
    if (why.empty()) why = house_lights_broken(P);
    if (why.empty()) why = house_dormers_broken(P);
    return why;
}

}  // namespace building_detail

// ------------------------------------------------------------ the trial --

std::string ArchitectureTrial::why() const {
    if (!broken.empty()) return "a house that is not sound: " + broken;
    if (!other.empty()) return "a building or a scene that cannot be built: " + other;
    if (barren > 0) return std::to_string(barren) + " of the rectangles that the sample scenes give a house take none";
    if (fit * 10 < tried * 9) return "only " + std::to_string(fit) + " of " + std::to_string(tried) + " houses fit, fewer than nine in ten";
    return "";
}

ArchitectureTrial try_architecture(const ArchitectureRecord& r, int houses) {
    ArchitectureTrial t;
    const int number = register_architecture(r);
    if (number < 0) {
        t.broken = "'" + r.name + "' is the name of a built-in architecture, and this is another";
        return t;
    }
    const auto house = [&](int w, int h, uint64_t seed) {
        Building b;
        b.x = 2, b.y = 3, b.w = w, b.h = h;
        b.seed = seed;
        b.architecture = number;
        return b;
    };
    // every rectangle that the sample scenes give a house takes some house: 4 x 4 to 6 x 6 tiles in the walled town,
    // 5 x 5 to 8 x 7 in the town
    for (int w = 4; w <= 8; ++w)
        for (int h = 4; h <= 7; ++h) {
            if (!(w <= 6 && h <= 6) && !(w >= 5 && h >= 5)) continue;
            std::string why;
            if (!check_building(house(w, h, 1), w + 4, h + 4, why)) ++t.barren;
        }
    // houses of every size from 3 x 4 to 12 x 10 tiles, the seed's own: each fits or is refused with a reason; one that
    // fits keeps the rules of houses
    const uint64_t kMapSeed = 9;
    for (int k = 0; k < houses; ++k) {
        const int w = 3 + k % 10, h = 4 + (k / 10) % 7;
        const Building b = house(w, h, static_cast<uint64_t>(k) * 7919 + 1);
        ++t.tried;
        std::string why;
        if (!check_building(b, w + 4, h + 4, why)) {
            ++t.refused;
            if (why.empty() && t.broken.empty()) t.broken = "a house " + std::to_string(w) + " x " + std::to_string(h) + " is refused without a reason";
            continue;
        }
        ++t.fit;
        if (!t.broken.empty()) continue;
        const Building s = settled(b, kMapSeed);
        const std::string broken = building_detail::house_rule_broken(s, kMapSeed);
        if (!broken.empty()) t.broken = "a house " + std::to_string(w) + " x " + std::to_string(h) + " (seed " + std::to_string(b.seed) + "): " + broken;
    }
    // the other kinds of building, on the rectangles that the sample scenes give them
    const auto other = [&](const char* kind, int w, int h) {
        Building b = house(w, h, 1);
        b.kind = kind;
        std::string why;
        if (t.other.empty() && !check_building(b, w + 4, h + 4, why)) t.other = std::string("a ") + kind + " " + std::to_string(w) + " x " + std::to_string(h) + ": " + why;
    };
    for (int w = 6; w <= 9; ++w)
        for (int h = 6; h <= 8; ++h) other("hall", w, h);
    for (int w = 3; w <= 7; ++w)
        for (int h = 4; h <= 6; ++h) other("module", w, h);
    // the sample scenes with buildings
    for (const char* scene : {"town", "walled", "works", "station"})
        for (uint64_t seed = 1; seed <= 3 && t.other.empty(); ++seed) {
            MapSpec spec;
            Records own;
            own.architectures.push_back(r);
            std::string why;
            if (!sample_map_in(scene, seed, r.name, &own, spec, why) || !check_map(spec, why)) t.other = std::string("the sample scene ") + scene + " of seed " + std::to_string(seed) + ": " + why;
        }
    return t;
}

}  // namespace spritegen::tiles
