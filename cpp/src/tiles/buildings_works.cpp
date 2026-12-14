// Tile generator: the hall of a works (see buildings.hpp), a few volumes on a
// plan grown by a grammar, drawn as solids in the view of what stands.
//
// The plan (plan_hall) is made in metres from the seed, the rectangle and the
// choices: a main hall under its roof (a gable along the front, a lantern: a
// gable with a monitor of louvres along its ridge, a sawtooth of north
// lights, or a gable to the street) and, as the seed and the room say, up to
// three additions: an office at one end, a lower lean-to along a side, an
// entrance block before the middle of the front (its own gable to the
// street, the door in it), a loading canopy over the door on brackets. The
// main hall's depth is the most of the seed's share that keeps everything
// inside the rectangle on the screen (but the stack, whose crown may rise a
// little above it) and every shadow inside the reach, found an eighth of a
// metre at a time, as a house's is. The stack, a round chimney of brick
// banded with stone, stands on the main roof: on its ridge, or near the back
// of a gable to the street, or on the back tooth of a sawtooth.
//
// A front is laid out as a house's: bays a metre apart about the door (the
// door's bay two metres wide), which have tall arched windows of small panes
// in iron frames and which louvred vents, by a row of rule 90 or 150 from a
// start that is its own mirror image; an office has sash windows on one floor
// or two, a lean-to one window, an entrance block the door and a half-round
// window in its gable. So every front is its own mirror image about the door
// or its middle. At dusk some windows are lit, never two alone that are
// mirror images about the door or the middle of their front.
//
// It is drawn with the solids of solids.hpp, as a house is: walls whose tops
// follow their roofs, roofs as prisms and slabs (a tooth of a sawtooth is a
// slab that leans on its glazing), so that the depth plane makes the ridges,
// the hips and the valleys; each front drawn flat first and laid on its wall.
// What stands out of a front is a solid of its own: the pilasters between
// the bays, the cornice under the eaves, the sills of the windows, the
// canopy; and of a roof: its caps, gutters and downpipes, the stack, the
// lantern. Where roofs meet, or a roof meets the stack, there is lead. The
// roofs are shaded by the light of the view, the fronts by the light of the
// fronts (front_light in solids.hpp).
//
// Lengths are in metres in the plan and in pixels of tiles of S.T pixels in
// the drawing (a metre is a tile's width); what is a pixel or two at 32 is
// chosen for each size, and a hall on tiles of 16 is drawn simpler (a
// mullion and transoms for panes, no voussoirs, frames of a pixel).
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles::building_detail {

namespace {

using Plan = HallPlan;
using Vol = HallPlan::Volume;

const double kOv = kHouseOver, kT = kHouseThick;
// How far a shadow may fall beyond the rectangle (building_reach, in tiles: metres across), less its fringe.
const double kShadowRoom = kBuildingReach / 32.0 - 0.125;
// The numbers of a hall's architecture (see architecture.hpp), as the plan and the drawing use them. In the classic
// architecture each is what it was when it was a constant here.
struct Nums {
    // The pitch of the main roofs and of the lantern, of an office's, of a lean-to, of a tooth of a sawtooth, of the
    // gable of an entrance block.
    double pitch, office_pitch, lean_pitch, tooth_pitch, entrance_pitch;
    // The walls of a hall of one storey and of two (the storeys of a works are tall); the tops of the walls of an office
    // (one floor of windows, two): half a metre under the hall's.
    double one, two, office_one, office_two;
    // The bays of a front: so far apart, the door's bay half a metre wider than the door; the door; the tall arched
    // windows (their half width, their sills and their heads up from the foot of the front and down from the top of its
    // wall).
    double bay, door_bay, door_w, door_h;
    double arch_half, arch_sill, arch_head;
    explicit Nums(int architecture) {
        const ArchitectureRecord::Hall& h = architecture_record(architecture).hall;
        pitch = h.pitch, office_pitch = h.office, lean_pitch = h.lean, tooth_pitch = h.tooth, entrance_pitch = h.entrance;
        one = h.storey, two = h.tall, office_one = h.storey - 0.5, office_two = h.tall - 0.5;
        bay = h.bay, door_w = h.door_w, door_h = h.door_h, door_bay = h.door_w + 0.5;
        arch_half = h.arch_w / 2, arch_sill = h.arch_sill, arch_head = h.arch_head;
    }
};
// The least depth of a hall and the most; the least depth of a tooth of a sawtooth.
const double kHallLeast = 3.0, kHallMost = 10.0, kToothLeast = 1.5;
// The stack: how far above the rectangle its crown may rise (in tiles of the screen), how far it rises above the ridge
// (at the most, and at the least where there is no room for more); its radii and the height of its crown (9, 11, 7 and 3
// pixels on tiles of 32).
const double kStackAbove = 1.25, kStackUp = 1.75, kStackLeast = 1.0;
const double kStackR = 9.0 / 32, kCrownR = 11.0 / 32, kFlueR = 7.0 / 32, kCrownH = 3.0 / 32;
// An office: its width at the least, its depth at the least; a
// lean-to: its width at the least, the top of its low wall at the least; an entrance block: its width, how far it stands
// out before the main front (which stands back so far), how far it runs back into the hall; a canopy: how far it reaches
// out from the wall.
const double kOfficeW = 2.25, kOfficeD = 3.0;
const double kLeanW = 1.75, kLeanLow = 1.75;
const double kEntranceW = 2.5, kEntranceOut = 0.75, kEntranceIn = 1.0;
const double kCanopyOut = 0.875;
// The lantern: how far in from the ends of the main roof it stops, how deep it is (north to south), how high its walls
// stand above the ridge.
const double kLanternIn = 1.0, kLanternD = 1.25, kLanternUp = 0.75;
// The plinth, the cornice; the pilasters (their width, how far they stand out).
const double kPlinth = 10.0 / 32, kCornice = 8.0 / 32, kPilaster = 10.0 / 32;

double down8(double v) { return std::floor(v * 8.0 + 1e-9) / 8.0; }
double down4(double v) { return std::floor(v * 4.0 + 1e-9) / 4.0; }
bool has(const std::vector<int>& parts, int part) { return std::find(parts.begin(), parts.end(), part) != parts.end(); }

// ============================================================ the plan ==

// What a volume's roof rises to, in metres (a sawtooth: the ridge of each tooth).
double ridge_z(const Vol& v) {
    switch (v.top) {
        case Plan::gable_x: return v.zw + kT + v.pitch * (v.y1 - v.y0) / 2;
        case Plan::gable_y: return v.zw + kT + v.pitch * (v.x1 - v.x0) / 2;
        case Plan::hip: return v.zw + kT + v.pitch * std::min(v.x1 - v.x0, v.y1 - v.y0) / 2;
        case Plan::saw: return v.zw + kT + v.pitch * (v.y1 - v.y0) / std::max(1, v.teeth);
        default: return v.zw + kT;
    }
}

// The height of the outer surface of a volume's roof over the line of its eaves (a lean-to: at its low side).
double eaves_z(const Vol& v) {
    if (v.top == Plan::lean_e || v.top == Plan::lean_w) return v.zw + kT - v.pitch * (v.x1 - v.x0 + kOv);
    return v.zw + kT - v.pitch * kOv;
}

// The top of the cap on a volume's ridge (a lean-to, a tooth: none).
double cap_z(const Vol& v) {
    if (v.top == Plan::lean_e || v.top == Plan::lean_w || v.top == Plan::saw) return ridge_z(v);
    return ridge_z(v) + kHouseCapR - kHouseCapSink;
}

// The highest row of the screen a volume reaches (in tiles of the rectangle, in the view V).
double top_row(const Projection& V, const Vol& v) {
    const double back = v.y0 - kOv, middle = (v.y0 + v.y1) / 2;
    switch (v.top) {
        case Plan::gable_y:
        case Plan::lean_e:
        case Plan::lean_w: return V.row(V3{0, back, cap_z(v)});
        case Plan::saw: return V.row(V3{0, v.y0, ridge_z(v)});  // (the ridge of the back tooth; its glazing faces away)
        default: return std::min(V.row(V3{0, back, eaves_z(v)}), V.row(V3{0, middle, cap_z(v)}));
    }
}

// How far east its shadow reaches, in the light of the view V: the most of x + 0.4 z over its roof.
double east_reach(const Projection& V, const Vol& v) {
    const double east = -V.to_light().x;
    const double X1 = v.x1 + kOv, ze = eaves_z(v), zr = cap_z(v);
    switch (v.top) {
        case Plan::gable_x:
        case Plan::saw: return X1 + east * zr;
        case Plan::hip: {
            const double X = v.x1 - v.x0 + 2 * kOv, Y = v.y1 - v.y0 + 2 * kOv;
            return std::max(X1 + east * ze, X1 - std::min(X, Y) / 2 + east * zr);
        }
        case Plan::gable_y: return std::max(X1 + east * ze, (v.x0 + v.x1) / 2 + east * zr);
        case Plan::lean_e: return std::max(v.x0 + east * zr, X1 + east * ze);
        default: return v.x1 + east * zr;
    }
}

// How far south its shadow reaches, in the light of the view V: the lowest row of the screen that the shadow of its
// roof falls on (of the front of its eaves, of the front end of a ridge; a sawtooth: of a ridge over its front wall,
// which is further than any tooth's).
double south_reach(const Projection& V, const Vol& v) {
    const auto row = [&](double y, double z) { return V.row(V.shadow(V3{0, y, z})); };
    const double Y1 = v.y1 + kOv, ze = eaves_z(v), zr = cap_z(v);
    switch (v.top) {
        case Plan::gable_x: return std::max(row(Y1, ze), row((v.y0 + v.y1) / 2, zr));
        case Plan::hip: {
            const double X = v.x1 - v.x0 + 2 * kOv, Y = v.y1 - v.y0 + 2 * kOv;
            return std::max(row(Y1, ze), row(Y1 - std::min(X, Y) / 2, zr));
        }
        default: return row(Y1, zr);
    }
}

// What the seed and the choices make of a hall, before its proportions are laid out.
struct Spec {
    int architecture = 0;
    int w = 7, h = 7;
    int storeys = 1, shape = 0, wall = 0, roof = 0;
    std::vector<int> parts;
    int office_side = 0, stack_at = 0;  // the side of the office (0 west, 1 east; a lean-to on the other); where the stack stands
    double f[12] = {};                  // how much of the room each proportion takes, 0 to 1
};

// The spans of a front that show: [x0, x1) less what stands before it.
std::vector<std::pair<double, double>> spans_of(double x0, double x1, std::vector<std::pair<double, double>> cut) {
    std::sort(cut.begin(), cut.end());
    std::vector<std::pair<double, double>> out;
    double at = x0;
    for (const auto& [a, b] : cut) {
        if (b <= at) continue;
        if (a > at) out.push_back({at, std::min(a, x1)});
        at = std::max(at, b);
        if (at >= x1) break;
    }
    if (at < x1) out.push_back({at, x1});
    out.erase(std::remove_if(out.begin(), out.end(), [](const std::pair<double, double>& s) { return s.second - s.first < 0.75 - 1e-9; }), out.end());
    return out;
}

enum class Fit { ok, no, shadow };

// Lays a hall out as the spec says, its proportions taking the share of the room its fractions give; `squeeze` keeps
// the main hall that much further from the east edge, so that its shadow stays in the reach.
Fit lay_out(const Spec& s, double squeeze, Plan& P) {
    P = Plan{};
    P.w = s.w, P.h = s.h, P.parts = s.parts;
    P.architecture = s.architecture;
    const Nums K(s.architecture);
    P.door_w = K.door_w, P.door_h = K.door_h;
    const Projection V = standing_view(s.h);
    const double W = s.w, H = s.h;  // (the front edge of the ground at y = H)
    const double east = -V.to_light().x, reach = W + kShadowRoom + 1e-9;
    const bool office = has(s.parts, kOffice), lean = has(s.parts, kLeanTo), entrance = has(s.parts, kEntrance), canopy = has(s.parts, kCanopy);
    if (entrance && canopy) return Fit::no;
    const double zm = s.storeys >= 2 ? K.two : K.one;
    const Plan::Top main_top = s.shape == 3 ? Plan::gable_y : (s.shape == 2 ? Plan::saw : Plan::gable_x);
    // ---- across: the office at one end, a lean-to at the other, the main hall between them, the squeeze on the east
    const double wo = office ? down4(kOfficeW + 0.75 * s.f[0]) : 0.0, wl = lean ? down4(kLeanW + 0.75 * s.f[1]) : 0.0;
    double left = kOv, right = W - kOv - squeeze;
    const int lean_side = 1 - s.office_side;
    if (office) (s.office_side == 0 ? left : right) += s.office_side == 0 ? wo : -wo;
    if (lean) (lean_side == 0 ? left : right) += lean_side == 0 ? wl : -wl;
    const double wm = down4(right - left + 1e-9);
    if (wm < 4.0 - 1e-9) return Fit::no;
    const double mx0 = left, mx1 = left + wm;
    const double set = entrance ? kEntranceOut : 0.0;  // the main front stands back behind an entrance block
    const double ym1 = H - set;
    // ---- the main hall, dm deep, its roof; the stack on it
    const auto main_of = [&](double dm) {
        Vol m;
        m.role = Plan::main;
        m.top = main_top;
        m.x0 = mx0, m.x1 = mx1, m.y1 = ym1, m.y0 = ym1 - dm, m.zw = zm;
        m.pitch = main_top == Plan::saw ? K.tooth_pitch : K.pitch;
        m.wall = s.wall, m.roof = s.roof;
        if (main_top == Plan::saw) m.teeth = std::max(1, static_cast<int>(std::floor(dm / kToothLeast + 1e-9)));
        return m;
    };
    // the lantern on a main hall's ridge
    const auto lantern_of = [&](const Vol& m) {
        Plan::Lantern l;
        l.has = s.shape == 1;
        const double mid = (m.y0 + m.y1) / 2;
        l.x0 = m.x0 + kLanternIn, l.x1 = m.x1 - kLanternIn, l.y0 = mid - kLanternD / 2, l.y1 = mid + kLanternD / 2;
        l.zw = ridge_z(m) + kLanternUp;
        return l;
    };
    const double lantern_ridge_up = kT + K.pitch * kLanternD / 2 + kHouseCapR - kHouseCapSink;  // (over the lantern's walls)
    // the stack: where it stands, the slope under it, how high it rises (as high as kStackUp above its ridge, less where
    // its crown would rise too far above the rectangle; below kStackLeast there is no room for it)
    const auto stack_of = [&](const Vol& m) {
        Plan::Stack st;
        st.r = kStackR, st.crown = kCrownR, st.flue = kFlueR, st.crown_h = kCrownH;
        double ridge = ridge_z(m);
        if (m.top == Plan::gable_y) {
            // on the west or the east slope, a metre from the ridge, near the back
            const double xc = (m.x0 + m.x1) / 2, side = s.stack_at % 2 == 0 ? -1.0 : 1.0;
            st.x = xc + side * std::min(1.0, (m.x1 - m.x0) / 2 - 0.75), st.y = m.y0 + 1.25;
            st.px = side < 0 ? m.x0 : m.x1, st.py = 0, st.pz = m.zw + kT, st.sx = side < 0 ? m.pitch : -m.pitch, st.sy = 0;
        } else if (m.top == Plan::saw) {
            // on the slope of the back tooth, near its ridge
            const double tooth = (m.y1 - m.y0) / m.teeth;
            static const double kAlong[4] = {0.25, 0.75, 1.0 / 3, 2.0 / 3};
            st.x = m.x0 + (m.x1 - m.x0) * kAlong[s.stack_at % 4];
            st.y = m.y0 + std::min(0.625, tooth / 2);
            st.px = 0, st.py = m.y0 + tooth, st.pz = m.zw + kT, st.sx = 0, st.sy = -m.pitch;
        } else {
            // on the ridge: near an end (beyond the lantern, if there is one), or a quarter of the way in
            static const double kAlong[4] = {0.0, 1.0, 0.25, 0.75};
            const double at = s.shape == 1 ? (s.stack_at % 2 == 0 ? 0.0 : 1.0) : kAlong[s.stack_at % 4];
            const double in = 0.5 + (s.shape == 1 ? 0.0 : 0.125);
            st.x = std::clamp(m.x0 + (m.x1 - m.x0) * at, m.x0 + in, m.x1 - in);
            st.y = (m.y0 + m.y1) / 2;
            st.px = 0, st.py = m.y1, st.pz = m.zw + kT, st.sx = 0, st.sy = -m.pitch;
        }
        st.x = std::round(st.x * 16) / 16;
        const auto roof_at = [&](double x, double y) { return st.pz + st.sx * (x - st.px) + st.sy * (y - st.py); };
        st.foot = std::min({roof_at(st.x - st.r, st.y + st.r), roof_at(st.x + st.r, st.y + st.r), roof_at(st.x - st.r, st.y - st.r), roof_at(st.x + st.r, st.y - st.r)});
        ridge = std::max(ridge, roof_at(st.x, st.y));
        // the highest it may rise: its crown's back edge (half its depth behind its middle on the screen) no further than
        // kStackAbove above the rectangle
        const double most = V.height_of_rows(V.row(V3{st.x, st.y - st.crown, 0}) + kStackAbove);
        st.top = std::min(ridge + kStackUp, down8(most));
        if (st.top < ridge + kStackLeast - 1e-9) st.top = -1;  // (no room)
        return st;
    };
    // ---- the additions that stand beside the main hall, for a depth of it
    const auto office_of = [&](const Vol& m) {
        Vol o;
        o.role = Plan::office;
        o.top = s.f[2] < 0.5 ? Plan::hip : Plan::gable_x;
        o.pitch = K.office_pitch;
        o.x0 = s.office_side == 0 ? mx0 - wo : mx1, o.x1 = o.x0 + wo;
        o.y1 = ym1, o.y0 = ym1 - std::min(m.y1 - m.y0, std::max(kOfficeD, down8(kOfficeD + 1.5 * s.f[3])));
        o.floors = s.storeys >= 2 ? 2 : 1;
        o.zw = o.floors == 2 ? K.office_two : K.office_one;
        o.wall = 0;  // brick, whatever the hall
        o.roof = s.f[4] < 0.6 ? 2 : s.roof;
        return o;
    };
    const auto lean_of = [&](const Vol& m) {
        Vol l;
        l.role = Plan::lean;
        l.top = lean_side == 0 ? Plan::lean_w : Plan::lean_e;
        l.pitch = K.lean_pitch;
        l.x0 = lean_side == 0 ? mx0 - wl : mx1, l.x1 = l.x0 + wl;
        l.y1 = ym1, l.y0 = ym1 - std::max(2.0, down8((m.y1 - m.y0) * (0.6 + 0.4 * s.f[5])));
        l.zw = m.zw - 0.25;  // (its high side, under the main eaves)
        l.wall = 2;
        l.roof = 0;
        return l;
    };
    const auto entrance_of = [&](const Vol& m) {
        Vol e;
        e.role = Plan::entrance;
        e.top = Plan::gable_y;
        e.pitch = K.entrance_pitch;
        const double we = std::min(down4(kEntranceW + 0.5 * s.f[6]), m.x1 - m.x0 - 1.5);
        const double xc = (m.x0 + m.x1) / 2;
        e.x0 = xc - we / 2, e.x1 = xc + we / 2, e.y1 = H;
        e.zw = m.zw - (s.f[7] < 0.5 ? 0.0 : 0.5);
        e.wall = s.wall, e.roof = s.roof;
        // it runs back into the hall until its ridge is well under the main roof's south slope (into a gable to the street:
        // a little way behind its wall)
        double in = kEntranceIn;
        if (m.top != Plan::gable_y) in = std::max(in, std::ceil((ridge_z(e) + 0.125 - m.zw - kT) / m.pitch * 8.0 - 1e-9) / 8.0);
        e.y0 = ym1 - std::min(in, (m.y1 - m.y0) - 0.5);
        return e;
    };
    // ---- with the main hall dm deep: does everything stay inside the rectangle on the screen (the stack's crown as far
    // above it as it may) and cast its shadow inside the reach?
    struct Trial {
        bool on_screen = true, in_reach = true;
    };
    const auto trial = [&](double dm) {
        Trial r;
        const Vol m = main_of(dm);
        std::vector<Vol> vols = {m};
        if (office) vols.push_back(office_of(m));
        if (lean) vols.push_back(lean_of(m));
        if (entrance) vols.push_back(entrance_of(m));
        for (const Vol& v : vols) {
            r.on_screen = r.on_screen && top_row(V, v) >= -1e-9;
            r.in_reach = r.in_reach && east_reach(V, v) <= reach;
        }
        const Plan::Lantern l = lantern_of(m);
        if (l.has) {
            r.on_screen = r.on_screen && V.row(V3{0, (l.y0 + l.y1) / 2, l.zw + lantern_ridge_up}) >= -1e-9 && V.row(V3{0, l.y0 - kOv, l.zw + kT}) >= -1e-9;
            r.in_reach = r.in_reach && l.x1 + kOv + east * (l.zw + lantern_ridge_up) <= reach;
        }
        const Plan::Stack st = stack_of(m);
        r.on_screen = r.on_screen && st.top > 0;
        r.in_reach = r.in_reach && st.x + st.crown + east * st.top <= reach;
        return r;
    };
    const auto fits = [&](double dm) {
        const Trial t = trial(dm);
        return t.on_screen && t.in_reach;
    };
    const double dm_min = main_top == Plan::saw ? 2 * kToothLeast : kHallLeast;
    {
        const Trial least = trial(dm_min);
        if (!least.on_screen) return Fit::no;
        if (!least.in_reach) return Fit::shadow;
    }
    // its depth: a share of the room there is for it, an eighth of a metre at a time; a sawtooth's in whole teeth
    double room = 0;
    while (dm_min + room + 0.125 <= kHallMost + 1e-9 && fits(dm_min + room + 0.125)) room += 0.125;
    double dm = dm_min + down8(room * (0.6 + 0.4 * s.f[8]));
    if (main_top == Plan::saw) {
        const int teeth = std::max(2, static_cast<int>(std::floor(dm / kToothLeast + 1e-9)));
        dm = std::min(dm, teeth * down8(dm / teeth));
    }
    // ---- the volumes
    Vol m = main_of(dm);
    P.volumes.push_back(m);
    P.lantern = lantern_of(m);
    P.stack = stack_of(m);
    if (office) P.volumes.push_back(office_of(m));
    if (lean) P.volumes.push_back(lean_of(m));
    if (entrance) {
        // (its ridge under the main ridge, and on a sawtooth inside the front tooth)
        const Vol e = entrance_of(m);
        if (cap_z(e) > ridge_z(m) - 0.25 + 1e-9) return Fit::no;
        if (m.top == Plan::saw && ym1 - e.y0 > (m.y1 - m.y0) / m.teeth + 1e-9) return Fit::no;
        P.volumes.push_back(e);
    }
    // a lean-to's low side high enough for its front, an office's ridge under the main eaves where it runs into the hall
    for (const Vol& v : P.volumes) {
        if (v.role == Plan::lean && v.zw + kT - v.pitch * (v.x1 - v.x0) < kLeanLow - 1e-9) return Fit::no;
        if (v.role == Plan::office && cap_z(v) > ridge_z(m) - 0.25 + 1e-9) return Fit::no;
    }
    // ---- everything inside the rectangle on the ground and on the screen, its shadow inside the reach
    bool shade_out = false;
    for (const Vol& v : P.volumes) {
        if (v.x0 - kOv < -1e-9 || v.x1 + kOv > W + 1e-9 || v.y1 > H + 1e-9 || top_row(V, v) < -1e-9) return Fit::no;
        // (to the south too: no hall of the classic architecture comes near it; one of high walls under a steep roof does)
        if (south_reach(V, v) > H + kShadowRoom + 1e-9) return Fit::no;
        if (east_reach(V, v) > reach) shade_out = true;
    }
    if (P.stack.top < 0) return Fit::no;
    if (V.row(V.shadow(V3{0, P.stack.y + P.stack.crown, P.stack.top})) > H + kShadowRoom + 1e-9) return Fit::no;
    if (P.stack.x + P.stack.crown + east * P.stack.top > reach) shade_out = true;
    if (shade_out) return Fit::shadow;
    // ---- the door: in the middle of the main front, or of the entrance block before it; a canopy over it
    P.door = (m.x0 + m.x1) / 2;
    if (canopy) {
        P.canopy.has = true;
        P.canopy.x0 = P.door - P.door_w / 2 - 0.375, P.canopy.x1 = P.door + P.door_w / 2 + 0.375;
        P.canopy.y0 = m.y1, P.canopy.y1 = m.y1 + kCanopyOut;
        P.canopy.z1 = P.door_h + 0.40625, P.canopy.z0 = P.canopy.z1 - 0.15625;
        if (P.canopy.z1 + 0.25 > m.zw - kCornice - 1e-9 || P.canopy.x1 + east * (P.canopy.z1 + 0.1) > reach) return Fit::no;
    }
    // ---- the fronts: the door's first
    const auto add_front = [&](int volume, double x0, double x1, double axis, bool door) {
        Plan::Front f;
        f.volume = volume, f.x0 = x0, f.x1 = x1, f.axis = axis, f.door = door;
        P.fronts.push_back(f);
        return static_cast<int>(P.fronts.size()) - 1;
    };
    int entrance_volume = -1;
    for (std::size_t k = 0; k < P.volumes.size(); ++k)
        if (P.volumes[k].role == Plan::entrance) entrance_volume = static_cast<int>(k);
    if (entrance_volume >= 0) {
        const Vol& e = P.volumes[static_cast<std::size_t>(entrance_volume)];
        add_front(entrance_volume, e.x0, e.x1, P.door, true);
        // the main front shows beside it, in two spans that are mirror images about the door
        for (const auto& sp : spans_of(m.x0, m.x1, {{e.x0 - kOv - 0.0625, e.x1 + kOv + 0.0625}})) add_front(0, sp.first, sp.second, P.door, false);
    } else {
        add_front(0, m.x0, m.x1, P.door, true);
    }
    for (std::size_t k = 1; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        if (v.role == Plan::office || v.role == Plan::lean) add_front(static_cast<int>(k), v.x0, v.x1, down8((v.x0 + v.x1) / 2), false);
    }
    P.symmetric = !office && !lean;
    if (P.symmetric)
        for (std::size_t a = 0; a < P.fronts.size(); ++a)
            for (std::size_t b = 0; b < P.fronts.size(); ++b)
                if (P.fronts[a].volume == P.fronts[b].volume && std::fabs(P.fronts[a].x0 + P.fronts[b].x1 - 2 * P.door) < 1e-9 &&
                    std::fabs(P.fronts[a].x1 + P.fronts[b].x0 - 2 * P.door) < 1e-9)
                    P.fronts[a].mirror = static_cast<int>(b);
    return Fit::ok;
}

// The additions a hall may take, in the order the grammar tries them.
const int kCandidates[4] = {kOffice, kLeanTo, kEntrance, kCanopy};

}  // namespace

const char* hall_part_name(int part) {
    switch (part) {
        case kOffice: return "office";
        case kLeanTo: return "lean-to";
        case kEntrance: return "entrance";
        case kCanopy: return "canopy";
        default: return "?";
    }
}

namespace {

// Lays a hall out: the additions the seed wants (as many as fit, the seed's first ones first), their sides as the seed
// says where they fit, else the other way round; the proportions as the seed says, or less where they do not fit. Null
// where not even the main hall fits (a rectangle that refuse_hall refuses).
bool plan_of(const Building& b, Plan& P) {
    FeatureRng rng(b.seed, salt("hall_plan"));
    Spec s;
    s.architecture = b.architecture;
    s.w = b.w, s.h = b.h;
    s.storeys = b.storeys == 1 ? 2 : 1;
    s.shape = std::clamp(b.shape, 0, 3);
    s.wall = std::clamp(b.wall, 0, 1);
    s.roof = std::clamp(b.roof, 0, 2);
    double f[12];
    for (double& v : f) v = rng.uniform();
    const int office_side = rng.below(2), stack_at = rng.below(4);
    const double r_count = rng.uniform();
    const uint64_t order = rng.next();
    // how many additions: none, one, two or three, as the seed has it
    const int want = r_count < 0.2 ? 0 : (r_count < 0.6 ? 1 : (r_count < 0.92 ? 2 : 3));
    std::vector<int> c(kCandidates, kCandidates + 4);
    for (std::size_t k = c.size(); k > 1; --k) std::swap(c[k - 1], c[static_cast<std::size_t>(hash3(order, static_cast<int64_t>(k), 1) % k)]);
    const auto sets_of = [&](int n) {
        std::vector<std::vector<int>> sets;
        for (int mask = 0; mask < 16; ++mask) {
            if (std::popcount(static_cast<unsigned>(mask)) != n) continue;
            std::vector<int> parts;
            for (int k = 0; k < 4; ++k)
                if (mask & (1 << k)) parts.push_back(c[static_cast<std::size_t>(k)]);
            if (has(parts, kEntrance) && has(parts, kCanopy)) continue;
            sets.push_back(parts);
        }
        std::stable_sort(sets.begin(), sets.end(), [&](const std::vector<int>& a, const std::vector<int>& bb) {
            int ra = 0, rb = 0;
            for (const int q : a) ra += static_cast<int>(std::find(c.begin(), c.end(), q) - c.begin());
            for (const int q : bb) rb += static_cast<int>(std::find(c.begin(), c.end(), q) - c.begin());
            return ra < rb;
        });
        return sets;
    };
    for (int n = want; n >= 0; --n)
        for (const std::vector<int>& parts : sets_of(n))
            for (int flip = 0; flip < 2; ++flip) {
                s.parts = parts;
                s.office_side = office_side ^ flip, s.stack_at = stack_at;
                for (const double share : {1.0, 0.5, 0.0}) {
                    for (int k = 0; k < 12; ++k) s.f[k] = f[k] * share;
                    for (int squeeze = 0; squeeze < 24; ++squeeze) {
                        const Fit fit = lay_out(s, squeeze * 0.125, P);
                        if (fit == Fit::ok) return true;
                        if (fit == Fit::no) break;
                    }
                }
            }
    return false;
}

}  // namespace

HallPlan plan_hall(const Building& b) {
    Plan P;
    const Nums K(b.architecture);
    if (!plan_of(b, P)) {
        // nothing fits (a rectangle the kind refuses): the main hall as small as it comes, as far as it goes
        Building least = b;
        least.storeys = 0, least.shape = 0;
        if (!plan_of(least, P)) {
            P = Plan{};
            P.w = b.w, P.h = b.h;
            P.architecture = b.architecture;
            P.door_w = K.door_w, P.door_h = K.door_h;
            Vol m;
            m.x0 = kOv, m.x1 = std::max(kOv + 1, b.w - kOv), m.y1 = b.h, m.y0 = b.h - kHallLeast, m.zw = K.one, m.pitch = K.pitch;
            P.volumes.push_back(m);
            P.door = (m.x0 + m.x1) / 2;
            Plan::Front f;
            f.volume = 0, f.x0 = m.x0, f.x1 = m.x1, f.axis = P.door, f.door = true;
            P.fronts.push_back(f);
            P.stack.r = kStackR, P.stack.crown = kCrownR, P.stack.flue = kFlueR, P.stack.crown_h = kCrownH;
            P.stack.x = m.x0 + 0.5, P.stack.y = (m.y0 + m.y1) / 2, P.stack.py = m.y1, P.stack.pz = m.zw + kT, P.stack.sy = -m.pitch;
            P.stack.foot = ridge_z(m) - 0.25, P.stack.top = ridge_z(m) + kStackLeast;
        }
    }
    // ---- the bays of each front, and which have windows, by a rule that keeps a row its own mirror image; which are lit
    FeatureRng looks(b.seed, salt("hall_fronts"));
    for (std::size_t k = 0; k < P.fronts.size(); ++k) {
        Plan::Front& fr = P.fronts[k];
        const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
        const int rule = looks.chance(0.5) ? 90 : 150;
        const int steps = 1 + looks.below(3);
        const uint64_t bits = looks.next(), lamp_bits = looks.next();
        const bool gable_lit = looks.chance(0.5);
        if (fr.mirror >= 0 && fr.mirror < static_cast<int>(k)) {
            // the mirror image of its partner
            const Plan::Front& o = P.fronts[static_cast<std::size_t>(fr.mirror)];
            fr.slot.clear();
            for (auto it = o.slot.rbegin(); it != o.slot.rend(); ++it) fr.slot.push_back(2 * P.door - *it);
            fr.window.assign(o.window.rbegin(), o.window.rend());
            fr.lit.assign(o.lit.rbegin(), o.lit.rend());
            continue;
        }
        fr.slot.clear();
        if (v.role == Plan::entrance) {
            // the door, and in its gable a half-round window, where the gable is tall enough
            fr.lunette = v.pitch * (v.x1 - v.x0) / 2 >= 0.75;
            fr.lunette_lit = gable_lit;
            continue;
        }
        if (v.role == Plan::main) {
            // about the door: bays from the door's bay out, each a metre, inside the span (the half of the main front
            // that its mirror image takes is laid out by it, about the door)
            for (int i = 0; i < 16; ++i) {
                const double off = K.door_bay / 2 + K.bay * (i + 0.5);
                for (const double x : {P.door - off, P.door + off})
                    if (x - K.bay / 2 >= fr.x0 + 0.25 - 1e-9 && x + K.bay / 2 <= fr.x1 - 0.25 + 1e-9) fr.slot.push_back(x);
            }
            std::sort(fr.slot.begin(), fr.slot.end());
            // the rhythm about the door: a row of rule 90 or 150 over the bays of both sides, its own mirror image
            const int n = static_cast<int>(fr.slot.size());
            int left = 0;
            for (const double x : fr.slot) left += x < P.door;
            const int half = std::max(left, n - left);
            std::vector<uint8_t> row = symmetric_row(2 * half, rule, steps, bits), lamps = symmetric_row(2 * half, 150, 2, lamp_bits);
            fr.window.assign(static_cast<std::size_t>(n), 0);
            fr.lit.assign(static_cast<std::size_t>(n), 0);
            int windows = 0;
            for (int i = 0; i < n; ++i) {
                // (the bay's place in the row: counted out from the door on its side)
                const double x = fr.slot[static_cast<std::size_t>(i)];
                const int out = static_cast<int>(std::lround((std::fabs(x - P.door) - K.door_bay / 2 - K.bay / 2) / K.bay));
                const int at = x < P.door ? half - 1 - out : half + out;
                fr.window[static_cast<std::size_t>(i)] = row[static_cast<std::size_t>(std::clamp(at, 0, 2 * half - 1))];
                fr.lit[static_cast<std::size_t>(i)] = lamps[static_cast<std::size_t>(std::clamp(at, 0, 2 * half - 1))];
                windows += fr.window[static_cast<std::size_t>(i)];
            }
            // a hall wants light: at least half its bays have windows; at dusk it is lit within, some windows or all
            if (windows * 2 < n) std::fill(fr.window.begin(), fr.window.end(), 1);
            int lit = 0;
            for (int i = 0; i < n; ++i) lit += fr.lit[static_cast<std::size_t>(i)] = fr.lit[static_cast<std::size_t>(i)] && fr.window[static_cast<std::size_t>(i)];
            if (lit == 0) fr.lit = fr.window;
            // a gable to the street over the door's front: a half-round window in it, on the axis
            if (v.top == Plan::gable_y && fr.door) fr.lunette = true, fr.lunette_lit = gable_lit;
            continue;
        }
        // an office: places a metre apart about its middle, each with half a metre either side inside its front; a lean-to:
        // one, in its middle
        const double room = std::min(fr.axis - fr.x0, fr.x1 - fr.axis) - 0.25;
        int n = 1;
        if (v.role == Plan::office) {
            const int odd = 2 * static_cast<int>(std::floor(room - 0.5 + 1e-9)) + 1, even = 2 * static_cast<int>(std::floor(room + 1e-9));
            n = std::max(1, std::max(odd, even));
        }
        for (int i = 0; i < n; ++i) fr.slot.push_back(fr.axis + (i - (n - 1) / 2.0));
        const std::vector<uint8_t> row = symmetric_row(n, rule, steps, bits), lamps = symmetric_row(n, 150, 2, lamp_bits);
        fr.window.assign(static_cast<std::size_t>(n), 1);
        fr.lit.assign(static_cast<std::size_t>(n), 0);
        int windows = 0;
        for (int i = 0; i < n; ++i) windows += row[static_cast<std::size_t>(i)];
        if (v.role == Plan::office && windows > 0 && windows < n) fr.window = row;
        for (int i = 0; i < n; ++i) fr.lit[static_cast<std::size_t>(i)] = fr.window[static_cast<std::size_t>(i)] && (lamps[static_cast<std::size_t>(i)] || n == 1);
    }
    // ---- at dusk: in no row of windows (one front, or fronts at one height) are two lit alone that are mirror images
    // about the door or about the middle of their front, as a pair of eyes would be: there the next pair out is lit as
    // well, else the one to the east is put out
    {
        struct Win {
            int front;
            std::size_t i;
            double x, axis;
        };
        std::vector<std::vector<Win>> rows;
        std::vector<std::pair<long, int>> keys;
        for (std::size_t k = 0; k < P.fronts.size(); ++k) {
            const Plan::Front& fr = P.fronts[k];
            const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
            // (the main front's windows and an office's lower ones stand at one height if their fronts stand on one line)
            const std::pair<long, int> key{std::lround(v.y1 * 64), v.role == Plan::main ? 0 : (v.role == Plan::office ? 1 : 2)};
            std::size_t r = 0;
            while (r < keys.size() && keys[r] != key) ++r;
            if (r == keys.size()) keys.push_back(key), rows.emplace_back();
            for (std::size_t i = 0; i < fr.slot.size(); ++i)
                if (fr.window[i]) rows[r].push_back({static_cast<int>(k), i, fr.slot[i], fr.axis});
        }
        for (const std::vector<Win>& row : rows) {
            std::vector<const Win*> lit;
            for (const Win& w : row)
                if (P.fronts[static_cast<std::size_t>(w.front)].lit[w.i]) lit.push_back(&w);
            if (lit.size() != 2) continue;
            const double sum = lit[0]->x + lit[1]->x;
            const bool pair = std::fabs(sum - 2 * P.door) < 1e-9 || (lit[0]->front == lit[1]->front && std::fabs(sum - 2 * lit[0]->axis) < 1e-9);
            if (!pair) continue;
            // the next pair out, if there is one, else put out the one to the east
            bool lighted = false;
            for (const Win& a : row)
                for (const Win& c : row) {
                    if (lighted || &a == &c || P.fronts[static_cast<std::size_t>(a.front)].lit[a.i] || P.fronts[static_cast<std::size_t>(c.front)].lit[c.i]) continue;
                    if (std::fabs(a.x + c.x - sum) < 1e-9 && a.x < c.x) {
                        P.fronts[static_cast<std::size_t>(a.front)].lit[a.i] = P.fronts[static_cast<std::size_t>(c.front)].lit[c.i] = 1;
                        lighted = true;
                    }
                }
            if (!lighted) {
                const Win* e = lit[0]->x > lit[1]->x ? lit[0] : lit[1];
                P.fronts[static_cast<std::size_t>(e->front)].lit[e->i] = 0;
            }
        }
    }
    // ---- downpipes at the corners of the main front that show, from its gutter (both, or neither, on a hall that is its
    // own mirror image)
    {
        const Vol& m = P.volumes[0];
        const double r_pipes = looks.uniform();
        bool west = true, east = true;
        for (const Vol& v : P.volumes)
            if (v.role == Plan::office || v.role == Plan::lean) (v.x1 <= m.x0 + 1e-9 ? west : east) = false;
        if (P.symmetric) P.downpipes = r_pipes < 0.75 ? 3 : 0;
        else P.downpipes = (west && r_pipes < 0.7 ? 1 : 0) | (east && (r_pipes >= 0.35 || !west) ? 2 : 0);
    }
    return P;
}

namespace {

// ============================================================ drawing ==

// The world a hall is drawn in.
struct World {
    const Scale& S;
    const Building& b;
    const Plan& P;
    Projection V;  // the view, in pixels
    int weather = 0, frame = 0;
    bool dusk = false, snowy = false;
    TorusLayout L;
    Grid stain, rust, moss, swept;
    World(const Scale& s, const Building& bb, const Plan& p, const Tint& tint, int w, int f)
        : S(s), b(bb), P(p), V(standing_view(p.h * s.T)), weather(w), frame(f), L(patches_of(bb)) {
        const Biome& biome = biome_of(tint);
        dusk = biome.lamps;
        snowy = biome.snow;
        stain = L.blobs(1, life_rule("B4678/S35678"), 0.44, 30);
        rust = weather >= 1 ? L.blobs(2, life_rule("B4678/S35678"), 0.42, 30) : Grid(1, 1);
        moss = weather >= 1 ? L.blobs(3, life_rule("B4678/S35678"), weather >= 2 ? 0.46 : 0.42, 30) : Grid(1, 1);
        swept = snowy ? L.blobs(5, life_rule("B4678/S35678"), 0.40, 30) : Grid(1, 1);
    }
    bool at(const Grid& g, int x, int y) const { return patch_at(S, g, x, y) != 0; }
    double T() const { return S.T; }
    // the row of the screen of a point in metres
    int row(double y, double z) const { return static_cast<int>(std::lround(V.row(V3{0, y * S.T, z * S.T}))); }
};

int cell(double v) { return static_cast<int>(std::floor(v)); }

// ------------------------------------------------------------- roofing --

// A point of a roof's slope (or of the slope of a tooth, a lean-to, the lantern): corrugated sheet, the standing seams of
// copper, or courses of slate, laid along the slope's eaves (on a slope that faces the south a course is a row of the
// screen, on one that faces east or west a column); tin rusts in patches, copper browns and greens, slate grows moss;
// in a frost, snow but where the wind has swept it.
Paint roofing(const World& w, int roof, const Surf& f, uint64_t seed) {
    const Scale& S = w.S;
    const int x = f.sx, y = f.sy;
    const int slope = f.slope;
    const bool ew = slope == 1 || slope == 2;
    const int light = slope == 0 ? 0 : (slope == 1 ? -1 : (slope == 2 ? 1 : -1));
    // across the courses, in pixels of the screen: up a south slope its rows, across an east or west one its columns
    const double rows_per = slope == 0 ? w.V.rows_back(1.0) + w.V.rows_up(f.n.y / std::max(1e-6, f.n.z)) : 1.0;
    const double v_screen = f.v * (slope == 0 ? rows_per : 1.0);
    const double u = f.u;
    if (w.snowy && !(w.at(w.swept, x, y) && hash3(seed, x / 3, y / 3) % 3 == 0)) {
        const int lap = floor_mod(cell(v_screen), std::max(2, S.px(roof == 2 ? 6 : 16)));
        return Paint{light < 0 ? kSnowShade : kSnow, (lap == 0 ? 6 : 7) + std::min(light, 0)};
    }
    if (roof == 2) {
        // slate: courses along the eaves, slates staggered, the course above throwing a shadow on the top of each
        const int ch = S.px(6), sw = S.px(10);
        const int course = floor_div(cell(v_screen), ch), rr = ch - 1 - floor_mod(cell(v_screen), ch);
        const int along = ew ? cell(u / w.V.rows_back(1.0)) : cell(u);  // (along the eaves, in pixels of the screen)
        const int lu = floor_mod(along + (course % 2) * (sw / 2) + static_cast<int>(hash3(seed, course, slope) % static_cast<uint64_t>(sw)), sw);
        int tone = rr == 0 ? 2 : (rr == 1 && ch >= 5 ? 3 : (lu == 0 ? 2 : (rr == ch - 1 ? 6 : 5)));
        if (w.weather >= 1 && w.at(w.moss, x, y) && (w.weather >= 2 || slope != 2) && rr > 0)
            return Paint{kMoss, (rr == ch - 1 ? 6 : 4) + std::min(light, 0)};
        return Paint{kSlate, tone + light - (hash3(seed, course * 977 + floor_div(along + (course % 2) * (sw / 2), sw), 3) % 7 == 0 ? 1 : 0)};
    }
    // tin and copper: the sheets run down the slope, ridged (tin) or seamed (copper) along it, lapped across it
    const int sheet = S.px(roof == 1 ? 24 : 32);
    const double across = ew ? u / std::max(1e-6, w.V.run_of_rows(1.0)) : u;  // along the eaves, in pixels of the screen
    const int a = cell(across), lap = floor_mod(cell(v_screen), sheet);
    int tone;
    if (roof == 1) {
        const int pan = S.px(8);
        tone = floor_mod(a, pan) == 0 ? 7 : (floor_mod(a, pan) == 1 ? 3 : 5);
    } else {
        static const int kRidges[4] = {6, 7, 5, 3};
        tone = kRidges[floor_mod(a, 4)];
    }
    if (lap == 0) tone = 2;      // where one sheet laps over the next
    else if (lap == 1) tone += 1;
    tone += light;
    uint8_t ramp = roof == 1 ? static_cast<uint8_t>(kCopper) : static_cast<uint8_t>(kTin);
    if (roof == 0 && w.weather >= 1 && w.at(w.rust, x, y) && (w.weather >= 2 || floor_mod(a, S.px(40)) < S.px(18))) ramp = kRust, tone = std::min(tone, 5);
    // copper browns with the years, and greens in patches when old
    if (roof == 1 && w.weather >= 1) ramp = w.weather >= 2 && w.at(w.rust, x, y) ? static_cast<uint8_t>(kVerdigris) : static_cast<uint8_t>(kCopperBrown);
    if (roof == 1 && w.weather == 1 && !w.at(w.rust, x, y)) ramp = kCopper;
    return Paint{ramp, tone};
}

// The skin of a roof: its slopes, the boards at the edge of its eaves (dark iron on tin and copper, timber on slate), the
// coping of a gable that faces the street.
struct RoofSkin {
    const World* w = nullptr;
    int roof = 0;
    uint64_t seed = 0;
    bool coping = false;  // a gable of brick that faces the street: a coping of stone along its edge
    double thick = 3;
    Paint operator()(const Surf& f) const {
        if (f.face == Face::roof) return roofing(*w, roof, f, seed);
        // the ends that face the south
        const double down = thick - f.v;  // rows down from the top of the boards (the roof's thickness is upright here)
        if (w->snowy && down < 1.0) return Paint{kSnow, 7};
        if (coping) return Paint{kStonePale, down < 1.0 ? 7 : (down >= thick - 1.0 ? 3 : 5)};
        if (roof == 2) return Paint{kBeam, down < 1.0 ? 6 : (down >= thick - 1.0 ? 2 : 4)};
        return Paint{kTinDark, down < 1.0 ? 6 : (down >= thick - 1.0 ? 2 : 4)};
    }
};

// ------------------------------------------------------------- fronts --

// A volume's south face as the screen shows it, in pixels of the rectangle.
struct FaceGeo {
    int x0 = 0, x1 = 0;  // its walls: columns [x0, x1)
    int foot = 0;        // the row under its foot
    double zw = 0;       // the top of its walls (a lean-to: the high one), in pixels
    double pitch = 0.5;
    Plan::Top top = Plan::gable_x;
    double wall_top(int x) const {
        const double c = x + 0.5;
        if (top == Plan::gable_y) return zw + pitch * std::min(c - x0, x1 - c);
        if (top == Plan::lean_e) return zw - pitch * (c - x0);
        if (top == Plan::lean_w) return zw - pitch * (x1 - c);
        return zw;
    }
    int first(int x) const { return static_cast<int>(std::ceil(foot - wall_top(x) - 0.5)); }
};

FaceGeo face_of(const World& w, const Vol& v) {
    const double T = w.T();
    FaceGeo g;
    g.x0 = static_cast<int>(std::lround(v.x0 * T));
    g.x1 = static_cast<int>(std::lround(v.x1 * T));
    g.foot = w.row(v.y1, 0);
    g.zw = v.zw * T;
    g.pitch = v.pitch;
    g.top = v.top == Plan::gable_y || v.top == Plan::lean_e || v.top == Plan::lean_w ? v.top : Plan::gable_x;
    return g;
}

// The rows of the screen a height on a front rises, given in metres.
int rows_m(const World& w, double m) { return static_cast<int>(std::lround(w.V.rows_up(m * w.T()))); }

// A pixel of brick in a wall: courses of four rows on tiles of 32 (three on smaller ones), bricks in a stretcher bond,
// some burnt, some orange; stained in patches. (u, v): columns east of the wall's west end, rows up from its foot.
void brick_px(const World& w, Flat& p, int x, int y, int u, int v, uint64_t seed, int light = 0) {
    const Scale& S = w.S;
    const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10), bond = bl / 2;
    const int course = floor_div(v, bc), lv = floor_mod(v, bc);
    const int uu = u + (course % 2) * bond, lu = floor_mod(uu, bl);
    if (lv == bc - 1 || lu == bl - 1) {
        p.put(x, y, kMortar, 4 + light);
        return;
    }
    const uint64_t r = hash3(seed, course, floor_div(uu, bl));
    const uint8_t ramp = r % 7 == 0 ? static_cast<uint8_t>(kBrickBurnt) : (r % 7 == 1 ? static_cast<uint8_t>(kBrickOrange) : static_cast<uint8_t>(kBrick));
    p.put(x, y, ramp, (lv == bc - 2 ? 5 : (lv == 0 ? 3 : 4)) + light - (w.at(w.stain, x, y) ? 1 : 0));
}

// A pixel of riveted iron plate: plates two metres wide and a metre and a quarter high, lapped, their rows of rivets
// along their edges (on tiles of 16 the seams alone).
void plate_px(const World& w, Flat& p, int x, int y, int u, int v, int light = 0) {
    const Scale& S = w.S;
    const int plate_w = S.px(64), plate_h = S.px(40), rivet = S.pick(4, 5, 6), inset = S.pick(2, 3, 4);
    const int lu = floor_mod(u, plate_w), lv = floor_mod(v, plate_h);
    int tone = 4;
    if (lu == 0 || lv == plate_h - 1) tone = 2;
    else if (lu == 1 || lv == plate_h - 2) tone = 5;
    if (!S.small()) {
        if ((lu == inset || lu == plate_w - inset) && lv % rivet == rivet / 2) tone = 6;
        if ((lv == plate_h - 1 - inset || lv == inset) && lu % rivet == rivet / 2) tone = 6;
    }
    uint8_t ramp = kPlate;
    if (w.weather >= 1 && w.at(w.rust, x, y) && (w.weather >= 2 || (u + v) % 3 == 0)) ramp = kRust;
    p.put(x, y, ramp, tone + light - (w.at(w.stain, x, y) ? 1 : 0));
}

// A pixel of corrugated sheet hung upright: ridges running up it, four pixels apart; rust low down with the years.
void sheet_px(const World& w, Flat& p, int x, int y, int u, int v, int light = 0) {
    static const int kRidges[4] = {5, 6, 4, 3};
    int tone = kRidges[floor_mod(u, 4)] + light;
    if (floor_mod(v, w.S.px(32)) == 0) tone -= 1;
    uint8_t ramp = kTin;
    if (w.weather >= 1 && w.at(w.rust, x, y) && (w.weather >= 2 || v < w.S.px(24))) ramp = kRust, tone = std::min(tone, 5);
    p.put(x, y, ramp, tone);
}

// The reveal of a hole set into a wall: the wall's thickness shows along the top of it and down its west side, in shade
// (two rows and two columns on tiles of 32, two and one on 24, one and one on 16).
int reveal_top(const Scale& S) { return S.pick(1, 2, 2); }
int reveal_west(const Scale& S) { return S.pick(1, 1, 2); }

// A tall window of small panes in iron frames, its head round, set into the wall: [cx - half, cx + half) from row top (the
// top of its arch) to bottom. Lit from within at dusk; old panes broken. (On tiles of 16 a mullion and transoms only.)
void arched_window(const World& w, Flat& p, int cx, int half, int top, int bottom, bool lit, uint8_t reveal_stuff, uint64_t id) {
    const Scale& S = w.S;
    const int spring = top + half;  // where the round head springs
    const int pane_w = S.pick(0, 5, 6), pane_h = S.pick(4, 6, 7);
    const int rt = reveal_top(S), rw = reveal_west(S);
    // inside the hole: under its round head, between its sides, above its sill
    const auto inside = [&](int x, int y) {
        const double dx = x + 0.5 - cx, dy = y + 0.5 - spring;
        return x >= cx - half && x < cx + half && y < bottom && (y >= spring || (y >= top && dx * dx + dy * dy < half * half));
    };
    for (int y = top; y < bottom; ++y)
        for (int x = cx - half; x < cx + half; ++x) {
            if (!inside(x, y)) continue;
            const double dx = x + 0.5 - cx;
            // the reveal: along the top of the hole (the underside of its head) and down its west side
            if (!inside(x, y - rt) || x < cx - half + rw) {
                p.put(x, y, reveal_stuff, x < cx - half + rw && inside(x, y - rt) ? 2 : 1);
                continue;
            }
            const int gx = pane_w ? floor_mod(x - (cx - half + rw), pane_w) : 0, gy = floor_mod(y - top, pane_h);
            const bool bar = (pane_w ? gx == pane_w - 1 : (x == cx - 1 || x == cx)) || gy == pane_h - 1 || y == bottom - 1;
            if (bar) {
                p.put(x, y, kIron, (pane_w ? gx == pane_w - 1 : true) && gy == pane_h - 1 ? 4 : 2);  // the iron of the frames
                continue;
            }
            if (lit) {
                p.put(x, y, kLamp, y > (top + bottom) / 2 ? 7 : 6);
                continue;
            }
            const int col = pane_w ? floor_div(x - (cx - half), pane_w) : (x < cx ? 0 : 1);
            const bool broken = w.weather >= 2 && hash3(id, col, floor_div(y - top, pane_h)) % 9 == 0;
            int tone = broken ? 0 : ((x - cx + y) % 13 == 0 ? 5 : (y < spring + pane_h ? 3 : 2));
            if (!broken && dx < 0 && y < (top + bottom) / 2) tone += 1;  // the sky in the upper left
            p.put(x, y, kGlass, tone);
        }
}

// A sash window: a frame of timber, two sashes, set into the wall (the office's).
void sash_window(const World& w, Flat& p, int cx, int half, int top, int bottom, bool lit, uint64_t id) {
    const Scale& S = w.S;
    const int rt = reveal_top(S), rw = reveal_west(S);
    const int meet = (top + bottom) / 2;
    for (int y = top; y < bottom; ++y)
        for (int x = cx - half; x < cx + half; ++x) {
            if (y < top + rt || x < cx - half + rw) {
                p.put(x, y, kBrick, y < top + rt ? 1 : 2);
                continue;
            }
            if (x == cx - half + rw || x == cx + half - 1 || y == top + rt || y == bottom - 1 || y == meet) {
                p.put(x, y, kWhite, (x == cx - half + rw || y == top + rt) ? 6 : 4);
                continue;
            }
            if (lit) {
                p.put(x, y, kLamp, y > meet ? 7 : 6);
                continue;
            }
            int tone = y < top + rt + S.px(2) ? 1 : 2;
            if (x < cx && y < meet) tone = 3;
            if (!S.small() && (id & 3) == 1 && x > cx && y > meet) tone = 0;  // a blind drawn
            p.put(x, y, kGlass, tone);
        }
}

// A louvred vent in a blank bay: slats that throw a shadow under them.
void vent(const World& w, Flat& p, int cx, int half, int top, int bottom) {
    const int slat = w.S.px(4);
    for (int y = top; y < bottom; ++y)
        for (int x = cx - half; x < cx + half; ++x) {
            const int v = y - top;
            if (x == cx - half || y == top) {
                p.put(x, y, kTinDark, 1);
                continue;
            }
            p.put(x, y, kTinDark, v % slat == 0 ? 6 : (v % slat == slat - 1 ? 1 : 3));
        }
}

// The arch of stone over a tall window: voussoirs about a keystone (on tiles of 16 a band rising to the keystone).
void stone_arch(const World& w, Flat& p, int cx, int half, int top, bool iron) {
    const Scale& S = w.S;
    const int ring = S.pick(2, 3, 3), spring = top + half;
    const double stone_angle = S.pick(0.55, 0.40, 0.33), joint_angle = S.pick(0.0, 0.07, 0.06);
    for (int y = top - ring; y < spring; ++y)
        for (int x = cx - half - ring; x < cx + half + ring; ++x) {
            const double dx = x + 0.5 - cx, dy = y + 0.5 - spring, d2 = dx * dx + dy * dy;
            if (d2 < half * half || d2 >= (half + ring) * (half + ring)) continue;
            if (iron) {
                p.put(x, y, kPlate, dy < -half * 0.7 ? 6 : 5);
                continue;
            }
            const double a = std::atan2(dy, dx) + 3.14159265358979;
            const bool key = std::fabs(dx) < S.pick(1.5, 2.0, 2.5);
            const bool joint = !key && !S.small() && std::fmod(a, stone_angle) < joint_angle;
            if (joint) p.put(x, y, kJoint, 3);
            else p.put(x, y, kStonePale, key ? 7 : (dx < 0 ? 6 : 5));
        }
}

// The door of a hall: two wide leaves of planks with battens and bolts, set back in the wall under an iron lintel, its
// reveal along the top and down its west side.
void hall_door(const World& w, Flat& p, int cx, int half, int top, int bottom, int paint) {
    const Scale& S = w.S;
    const uint8_t leaf = static_cast<uint8_t>(kGreen + paint);
    const int lintel = S.px(6), stud = S.pick(4, 5, 6), plank = S.px(7), b1 = S.px(20), b2 = S.px(50);
    const int rt = reveal_top(S), rw = reveal_west(S);
    for (int y = top - lintel; y < top; ++y)
        for (int x = cx - half - S.px(4); x < cx + half + S.px(4); ++x)
            p.put(x, y, kIron, y == top - lintel ? 6 : (y == top - 1 ? 2 : (floor_mod(x - cx, stud) == 0 && y == top - lintel / 2 && !S.small() ? 7 : 4)));
    for (int y = top; y < bottom; ++y)
        for (int x = cx - half; x < cx + half; ++x) {
            const int u = x - (cx - half), v = y - top;
            if (v < rt || u < rw) {
                p.put(x, y, kBrick, v < rt ? 1 : 2);  // the reveal, in shade
                continue;
            }
            int tone = floor_mod(u - rw, plank) == plank - 1 ? 2 : (floor_mod(u - rw, plank) == 0 ? 5 : 4);
            if (x == cx - 1 || x == cx) tone = 1;  // the leaves meet
            if (v < rt + S.px(3)) tone -= 1;      // the shade under the lintel
            if (v == b1 || v == b2) tone = 6;     // the battens
            p.put(x, y, leaf, tone);
            if ((v == b1 || v == b2) && floor_mod(u - rw, plank) == S.px(3)) p.put(x, y, kIron, 6);  // bolts
        }
}

// A half-round window in a gable: its flat sill on row `bottom`, its middle on cx; bars that run out from the middle of
// its sill (never a dot in it).
void lunette(const World& w, Flat& p, int cx, int r, int bottom, bool lit) {
    const Scale& S = w.S;
    for (int y = bottom - r; y < bottom; ++y)
        for (int x = cx - r; x < cx + r; ++x) {
            const double dx = x + 0.5 - cx, dy = y + 0.5 - bottom, d2 = dx * dx + dy * dy;
            if (d2 >= r * r) continue;
            if (d2 >= (r - 1.2) * (r - 1.2) || y == bottom - 1) {
                p.put(x, y, kStonePale, dx < 0 ? 6 : 4);  // its frame
                continue;
            }
            const bool bar = !S.small() && (std::fabs(dx) < 0.6 || std::fabs(std::fabs(dx) + dy) < 0.7);
            if (bar) p.put(x, y, kIron, 3);
            else if (lit) p.put(x, y, kLamp, 7);
            else p.put(x, y, kGlass, dx < 0 && dy < -r / 2.0 ? 3 : 2);
        }
}

// Draws the south face of a volume flat: its wall (brick, riveted iron or sheet), its plinth, its windows and vents, its
// door, a gable's half-round window, and the dentils under the cornice.
Flat draw_front(const World& w, int volume) {
    const Scale& S = w.S;
    const Plan& P = w.P;
    const Nums K(P.architecture);
    const Vol& v = P.volumes[static_cast<std::size_t>(volume)];
    const double T = w.T();
    const FaceGeo g = face_of(w, v);
    int top_y = g.foot;
    for (int x = g.x0; x < g.x1; ++x) top_y = std::min(top_y, g.first(x));
    Flat p(g.x0 - S.px(8), top_y - 2, g.x1 - g.x0 + 2 * S.px(8), g.foot - top_y + 2 + S.px(4));
    const int x0 = g.x0, x1 = g.x1, H = g.foot;
    const int plinth = rows_m(w, kPlinth);
    const uint64_t seed = hash3(w.b.seed, volume, 0x4a11);
    const auto in_front = [&](int x, int y) { return x >= x0 && x < x1 && y >= g.first(x) && y < H; };
    // ---- the wall
    for (int y = top_y; y < H; ++y)
        for (int x = x0; x < x1; ++x) {
            if (!in_front(x, y)) continue;
            const int u = x - x0, vv = H - 1 - y;
            if (vv < plinth && v.wall != 2) {
                // a plinth of blue engineering brick, in courses of its own
                const int pc = S.px(5), pl = S.px(12), course = vv / pc, lv = vv % pc, lu = floor_mod(u + (course % 2) * (pl / 2), pl);
                const bool joint = lv == pc - 1 || lu == pl - 1;
                p.put(x, y, joint ? kMortar : kPlate, joint ? 3 : (lv == pc - 2 ? 5 : 4));
                continue;
            }
            if (v.wall == 1) plate_px(w, p, x, y, u, vv - plinth);
            else if (v.wall == 2) sheet_px(w, p, x, y, u, vv);
            else brick_px(w, p, x, y, u, vv - plinth, seed);
        }
    // ---- the windows, vents and the door of each front of this volume
    const uint8_t reveal_stuff = v.wall == 1 ? kPlate : (v.wall == 2 ? kTinDark : kBrick);
    for (const Plan::Front& fr : P.fronts) {
        if (fr.volume != volume) continue;
        if (fr.door) {
            const int cx = static_cast<int>(std::lround(P.door * T)), half = static_cast<int>(std::lround(P.door_w * T / 2));
            hall_door(w, p, cx, half, H - rows_m(w, P.door_h), H, w.b.paint);
        }
        for (std::size_t i = 0; i < fr.slot.size(); ++i) {
            const int cx = static_cast<int>(std::lround(fr.slot[i] * T));
            const uint64_t id = hash3(seed, static_cast<int64_t>(i), cx);
            const bool lit = w.dusk && fr.lit[i];
            if (v.role == Plan::main) {
                const int half = static_cast<int>(std::lround(K.arch_half * T)), top = H - rows_m(w, v.zw - K.arch_head), bottom = H - rows_m(w, K.arch_sill);
                if (fr.window[i]) {
                    stone_arch(w, p, cx, half, top, v.wall == 1);
                    arched_window(w, p, cx, half, top, bottom, lit, reveal_stuff, id);
                } else {
                    vent(w, p, cx, S.px(8), top + rows_m(w, 0.25), top + rows_m(w, 0.75));
                }
            } else if (v.role == Plan::office) {
                const int half = S.pick(4, 6, 8);
                const auto floor_at = [&](double sill, double head) { sash_window(w, p, cx, half, H - rows_m(w, head), H - rows_m(w, sill), lit, id); };
                if (fr.window[i]) {
                    floor_at(0.75, 1.875);
                    if (v.floors == 2) floor_at(2.25, 3.125);
                }
            } else if (fr.window[i]) {
                // a lean-to: a small window of four panes
                const int half = S.pick(4, 6, 7), top = H - rows_m(w, 1.5), bottom = H - rows_m(w, 0.75);
                sash_window(w, p, cx, half, top, bottom, lit, id);
            }
        }
        if (fr.lunette) {
            // in the gable: on the axis, its sill a little over the top of the walls
            const int cx = static_cast<int>(std::lround(fr.axis * T));
            const double gable = v.pitch * (v.x1 - v.x0) / 2;  // (how high the gable rises, in metres)
            const int r = std::max(S.px(5), static_cast<int>(std::lround(std::min(0.5, gable * 0.55) * T)));
            lunette(w, p, cx, r, H - rows_m(w, v.zw + 0.125), w.dusk && fr.lunette_lit);
        }
    }
    // ---- the dentils under the cornice (a brick or iron front under a cornice: the main hall's)
    if (v.role == Plan::main) {
        const int dentil = S.pick(4, 5, 6), row = H - rows_m(w, v.zw - kCornice);
        for (int x = x0; x < x1; ++x)
            if (floor_mod(x, dentil) < dentil / 2 && in_front(x, row)) p.put(x, row, kStonePale, 4), p.put(x, row + 1, kStonePale, 2);
    }
    return p;
}

// ------------------------------------------------------------ the stack --

Paint stack_flue(const Scale& S, const Surf& f) {
    // the inside of the flue, seen through its mouth: brick by the rim, soot further down
    if (f.v < S.d(4)) return Paint{kBrick, f.v < S.d(2) ? 3 : 2};
    return Paint{kSoot, f.v < S.d(8) ? 2 : 1};
}

void draw_hall(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade) {
    const Plan P = plan_hall(s);
    const Nums K(P.architecture);
    const World w(S, s, P, tint, weather, frame);
    const double T = S.T;
    const Projection& V = w.V;
    Solids so(p, V);
    // what each shape is: which light shades it, where lead is laid
    enum class Part : uint8_t { wall, roof, cap, stack, dress, gutter, pipe, lantern };
    struct Of {
        Part part;
        int volume;
    };
    std::vector<Of> of;
    const auto tag = [&](Part part, int volume) {
        while (static_cast<int>(of.size()) < so.count()) of.push_back({part, volume});
    };
    const auto roof_of = [&](const Vol& v) {
        Roof r;
        switch (v.top) {
            case Plan::gable_x: r.kind = Roof::gable_x; break;
            case Plan::gable_y: r.kind = Roof::gable_y; break;
            case Plan::lean_e: r.kind = Roof::lean_e; break;
            case Plan::lean_w: r.kind = Roof::lean_w; break;
            default: r.kind = Roof::hip; break;
        }
        r.x0 = v.x0 * T, r.x1 = v.x1 * T, r.y0 = v.y0 * T, r.y1 = v.y1 * T;
        r.zw = v.zw * T;
        r.pitch = v.pitch;
        r.over = kOv * T;
        r.thick = kT * T;
        return r;
    };
    std::vector<Flat> fronts(P.volumes.size());
    for (std::size_t k = 0; k < P.volumes.size(); ++k) fronts[k] = draw_front(w, static_cast<int>(k));
    const auto snowed = [&](const Surf& f) { return w.snowy && f.face == Face::top; };
    // ---- the volumes: walls under their roofs (a sawtooth: teeth that lean on their glazing, over a flat top)
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        const int kv = static_cast<int>(k);
        const Flat& front = fronts[k];
        const uint8_t stuff = v.wall == 1 ? kPlate : (v.wall == 2 ? kTin : kBrick);
        const auto wall_skin = [&front, stuff](const Surf& f) -> Paint {
            if (f.face == Face::south) {
                const Ink i = front.get(f.sx, f.sy);
                if (i.ramp != kAir) return Paint{i.ramp, i.tone};
            }
            return Paint{stuff, 4};
        };
        RoofSkin skin;
        skin.w = &w, skin.roof = v.roof, skin.seed = hash3(s.seed, kv, 0x2f), skin.thick = kT * T;
        skin.coping = v.top == Plan::gable_y && v.wall == 0;
        if (v.top == Plan::saw) {
            Roof flat = roof_of(v);
            flat.kind = Roof::gable_x;
            add_walls(so, flat, 0, wall_skin);
            tag(Part::wall, kv);
            const double tooth = (v.y1 - v.y0) * T / v.teeth;
            for (int t = 0; t < v.teeth; ++t) {
                Roof r = roof_of(v);
                r.kind = Roof::lean_s;
                r.y0 = v.y0 * T + t * tooth, r.y1 = r.y0 + tooth;
                r.zw = v.zw * T + v.pitch * tooth;  // (its high side, at its glazing)
                add_roof(so, r, std::cref(skin));
            }
            tag(Part::roof, kv);
            continue;
        }
        const Roof r = roof_of(v);
        add_walls(so, r, 0, wall_skin);
        tag(Part::wall, kv);
        add_roof(so, r, skin);
        tag(Part::roof, kv);
    }
    // ---- the lantern: a low box of louvres along the ridge, under a gable of its own
    if (P.lantern.has) {
        const Plan::Lantern& l = P.lantern;
        Roof r;
        r.kind = Roof::gable_x;
        r.x0 = l.x0 * T, r.x1 = l.x1 * T, r.y0 = l.y0 * T, r.y1 = l.y1 * T, r.zw = l.zw * T, r.pitch = K.pitch, r.over = S.d(2), r.thick = S.d(2.5);
        const int post = S.px(24), slat = S.pick(2, 3, 3);
        add_walls(so, r, (ridge_z(P.volumes[0]) - 0.5) * T, [&](const Surf& f) -> Paint {
            if (f.face != Face::south) return Paint{kTinDark, 3};
            const int u = cell(f.u), down = cell(r.zw - f.p.z);
            if (floor_mod(u, post) < S.px(2)) return Paint{kIron, floor_mod(u, post) == 0 ? 5 : 3};  // its posts
            if (down < S.px(2)) return Paint{kIron, down == 0 ? 2 : 3};                                // its head
            return Paint{kTinDark, down % slat == 0 ? 6 : (down % slat == slat - 1 ? 1 : 3)};          // the louvres
        });
        tag(Part::lantern, 0);
        RoofSkin skin;
        skin.w = &w, skin.roof = P.volumes[0].roof, skin.seed = hash3(s.seed, 77, 0x2f), skin.thick = S.d(2.5);
        add_roof(so, r, skin);
        tag(Part::roof, 50);
    }
    // ---- the caps along every ridge and hip (of a gable, a hip, the lantern; a lean-to and a tooth have none)
    const double cap_r = kHouseCapR * T, cap_sink = kHouseCapSink * T;
    const auto cap_skin = [&](uint8_t ramp) {
        return [&w, ramp](const Surf& f) -> Paint {
            const int tone = f.band >= 7 ? 7 : (f.band >= 6 ? 6 : (f.band >= 5 ? 5 : (f.band >= 4 ? 4 : 3)));
            if (w.snowy && f.n.z > 0.35) return Paint{kSnow, f.n.z > 0.8 ? 7 : 6};
            return Paint{ramp, tone};
        };
    };
    const auto caps_of = [&](const Roof& r, uint8_t ramp, int volume) {
        const double X0 = r.x0 - r.over, X1 = r.x1 + r.over, Y0 = r.y0 - r.over, Y1 = r.y1 + r.over, ze = r.eaves(), zr = r.ridge() - cap_sink;
        const double xc = (r.x0 + r.x1) / 2, yc = (r.y0 + r.y1) / 2;
        switch (r.kind) {
            case Roof::gable_x: so.lying(V3{X0, yc, zr}, V3{X1, yc, zr}, cap_r, cap_skin(ramp)); break;
            case Roof::gable_y: so.lying(V3{xc, Y0, zr}, V3{xc, Y1, zr}, cap_r, cap_skin(ramp)); break;
            case Roof::hip: {
                const double X = X1 - X0, Y = Y1 - Y0, h = std::min(X, Y) / 2, z0 = ze - cap_sink, in = hip_cap_step(cap_r, r.pitch);
                const auto hip = [&](double cx, double cy, double ex, double ey) {
                    const double sx = ex > cx ? 1 : -1, sy = ey > cy ? 1 : -1;
                    so.rod(V3{cx + sx * in, cy + sy * in, z0 + r.pitch * in}, V3{ex, ey, zr}, cap_r, cap_skin(ramp));
                };
                if (X >= Y) {
                    if (X - Y > 1e-6) so.lying(V3{X0 + h, yc, zr}, V3{X1 - h, yc, zr}, cap_r, cap_skin(ramp));
                    for (const double y : {Y0, Y1}) hip(X0, y, X0 + h, yc), hip(X1, y, X1 - h, yc);
                } else {
                    so.lying(V3{xc, Y0 + h, zr}, V3{xc, Y1 - h, zr}, cap_r, cap_skin(ramp));
                    for (const double x : {X0, X1}) hip(x, Y0, xc, Y0 + h), hip(x, Y1, xc, Y1 - h);
                }
                break;
            }
            default: break;
        }
        tag(Part::cap, volume);
    };
    const auto cap_ramp = [](int roof) { return roof == 2 ? static_cast<uint8_t>(kSlateDark) : (roof == 1 ? static_cast<uint8_t>(kCopper) : static_cast<uint8_t>(kTinDark)); };
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        if (v.top == Plan::gable_x || v.top == Plan::gable_y || v.top == Plan::hip) caps_of(roof_of(v), cap_ramp(v.roof), static_cast<int>(k));
        if (v.top == Plan::saw) {
            // the ridge of every tooth, where its slope meets the head of its glazing: a roll of lead along it, proud of the
            // slope, so that each tooth reads apart from the one behind it
            const double tooth = (v.y1 - v.y0) * T / v.teeth, roll = S.pick(1.75, 2.25, 2.75), zr = (v.zw + kT) * T + v.pitch * tooth - roll * 0.5;
            const auto lead = [&w](const Surf& f) -> Paint {
                if (w.snowy && f.n.z > 0.35) return Paint{kSnow, f.n.z > 0.8 ? 7 : 6};
                return Paint{kTinDark, f.n.z > 0.8 ? 6 : (f.n.y > 0.3 ? 3 : 4)};
            };
            for (int t = 0; t < v.teeth; ++t) {
                const double y = v.y0 * T + t * tooth + roll;
                so.lying(V3{(v.x0 - kOv) * T + 0.5, y, zr}, V3{(v.x1 + kOv) * T - 0.5, y, zr}, roll, lead);
            }
            tag(Part::cap, static_cast<int>(k));
        }
    }
    if (P.lantern.has) {
        Roof r;
        r.kind = Roof::gable_x;
        r.x0 = P.lantern.x0 * T, r.x1 = P.lantern.x1 * T, r.y0 = P.lantern.y0 * T, r.y1 = P.lantern.y1 * T, r.zw = P.lantern.zw * T, r.pitch = K.pitch, r.over = S.d(2),
        r.thick = S.d(2.5);
        caps_of(r, cap_ramp(P.volumes[0].roof), 50);
    }
    // ---- the stack: a cylinder of brick banded with stone on the slope it stands on (its foot follows the slope), its
    // crown a ring of stone round its mouth; soot near the top
    double mouth_x = 0, mouth_y = 0;
    {
        const Plan::Stack& st = P.stack;
        const double cx = st.x * T, cy = st.y * T, r = st.r * T, crown = st.crown * T, flue = st.flue * T, ch = st.crown_h * T, top = st.top * T;
        so.floor(st.px * T, st.py * T, st.pz * T, st.sx, st.sy);
        const double foot = (st.foot - 0.5) * T, neck = top - ch;
        const int band = S.px(24), stone = S.px(4), course = S.px(4), brick = S.px(5), bond = S.px(2), soot = S.px(14);
        const uint64_t seed = hash3(s.seed, 5, 0x57ac);
        so.cylinder(V3{cx, cy, foot}, r, neck - foot, [&, neck](const Surf& f) -> Paint {
            if (f.face == Face::inside) return stack_flue(S, f);
            if (f.face != Face::side) return Paint{kSoot, 1};
            const int down = cell(neck - f.p.z);  // rows below the crown
            int tone = f.band;
            const int in_band = floor_mod(down, band);
            if (in_band >= band - stone) return Paint{kStonePale, tone + (in_band == band - stone ? 1 : 0)};
            const int c = floor_div(down, course), along = cell(f.u) + (c % 2) * bond;
            if (floor_mod(down, course) == course - 1 || floor_mod(along, brick) == brick - 1) tone -= 1;
            if (down < soot) {
                if (!S.small() && hash3(seed, along, down) % 3 == 0) return Paint{kSoot, 3};
                tone -= 1;
            }
            return Paint{kBrick, tone};
        }, flue);
        const double sooty = flue + S.d(2);
        so.cylinder(V3{cx, cy, neck}, crown, ch, [&](const Surf& f) -> Paint {
            if (f.face == Face::inside) return stack_flue(S, f);
            if (f.face == Face::side) {
                const int row = cell(ch - f.v);  // 0 under the rim
                return Paint{kStonePale, f.band + (row == 0 ? 2 : (row >= cell(ch) - 1 ? -2 : 0))};
            }
            const double d2 = f.u * f.u + f.v * f.v, lean = f.u + f.v;  // (u east and v south of the axis, on the ground)
            if (w.snowy && d2 > sooty * sooty) return Paint{kSnow, lean < -0.3 * crown ? 8 : 7};
            if (!S.small() && d2 < sooty * sooty && hash3(seed, cell(f.u) + 4096, cell(f.v) + 4096) % 3 == 0) return Paint{kSoot, 3};
            return Paint{kStonePale, lean < -0.5 * crown ? 6 : (lean > 0.6 * crown ? 4 : 5)};
        }, flue);
        so.floor(0, 0, 0);
        tag(Part::stack, 300);
        mouth_x = cx, mouth_y = V.row(V3{cx, cy, top});
    }
    // ---- gutters along the south eaves of the main hall (and of an office), downpipes from the main gutter down the
    // corners of the main front
    {
        const double gr = S.pick(1.0, 1.25, 1.5), pr = S.pick(0.75, 1.0, 1.25);
        const auto metal = [&w](const Surf& f) -> Paint {
            if (w.snowy && f.n.z > 0.5) return Paint{kSnow, 7};
            const int tone = f.band >= 7 ? 6 : (f.band >= 6 ? 5 : (f.band >= 4 ? 4 : 3));
            return Paint{w.weather >= 2 ? kVerdigris : kCopper, tone};
        };
        double zg = 0, yg = 0;
        bool main_gutter = false;
        for (std::size_t k = 0; k < P.volumes.size(); ++k) {
            const Vol& v = P.volumes[k];
            if (!(v.role == Plan::main || v.role == Plan::office) || !(v.top == Plan::gable_x || v.top == Plan::hip || v.top == Plan::saw)) continue;
            const double X0 = v.x0 * T - kOv * T, X1 = v.x1 * T + kOv * T, Y1 = v.y1 * T + kOv * T, z = (eaves_z(v) - kT) * T + gr * 0.5;
            so.lying(V3{X0 + 0.5, Y1 + gr, z}, V3{X1 - 0.5, Y1 + gr, z}, gr, metal);
            tag(Part::gutter, static_cast<int>(k));
            if (k == 0) zg = z, yg = Y1 + gr, main_gutter = true;
        }
        const Vol& m = P.volumes[0];
        for (const int side : {1, 2}) {
            if (!main_gutter || !(P.downpipes & side)) continue;
            const double x = side == 1 ? m.x0 * T + pr + S.d(2) : m.x1 * T - pr - S.d(2), y = m.y1 * T + pr + 0.25, bend = zg - gr - S.d(6);
            so.rod(V3{x, yg, zg - gr * 0.5}, V3{x, y, bend}, pr, metal);
            so.cylinder(V3{x, y, 0}, pr, bend, [&metal, &S](const Surf& f) -> Paint {
                if (floor_mod(cell(f.v), S.px(24)) == S.px(12)) return Paint{kBrass, 5};  // the brackets that hold it to the wall
                return metal(f);
            });
            tag(Part::pipe, 0);
        }
    }
    // ---- what stands out of the fronts: pilasters between the bays of the main front (with a base of stone), the cornice
    // under its eaves, a sill under every window, the canopy over the door on its brackets
    {
        const auto stone = [&snowed](const Surf& f) -> Paint {
            if (f.face == Face::top) return snowed(f) ? Paint{kSnow, 7} : Paint{kStonePale, 7};
            return Paint{kStonePale, f.v < 1.0 ? 3 : 5};
        };
        for (std::size_t k = 0; k < P.fronts.size(); ++k) {
            const Plan::Front& fr = P.fronts[k];
            const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
            const double y1 = v.y1 * T, out = S.pick(1.0, 1.5, 2.0);
            if (v.role == Plan::main) {
                const bool iron = v.wall == 1;
                // pilasters: at the ends of the front, and where its bays meet (either side of the door's bay, and every metre
                // out from it), all mirror images about the door
                std::vector<double> at;
                if (std::fabs(fr.x0 - v.x0) < 1e-9) at.push_back(v.x0);
                if (std::fabs(fr.x1 - v.x1) < 1e-9) at.push_back(v.x1 - kPilaster);
                for (int k = 0; k < 16; ++k)
                    for (const double c : {P.door - K.door_bay / 2 - k * K.bay, P.door + K.door_bay / 2 + k * K.bay})
                        if (c - kPilaster / 2 >= fr.x0 + kPilaster - 1e-9 && c + kPilaster / 2 <= fr.x1 - kPilaster + 1e-9) at.push_back(c - kPilaster / 2);
                std::sort(at.begin(), at.end());
                const double zp = kPlinth * T, zc = (v.zw - kCornice) * T;
                for (const double x : at) {
                    const double a = x * T, b = (x + kPilaster) * T;
                    so.box(V3{a, y1, zp}, V3{b, y1 + out, zc}, [&, iron, a, b](const Surf& f) -> Paint {
                        if (f.face == Face::top) return Paint{iron ? kPlate : kBrick, 6};
                        const int u = cell(f.p.x - a), vv = cell(f.v);
                        if (!iron && vv < S.px(4)) return Paint{kStonePale, u == 0 ? 6 : (f.p.x > b - 1.5 ? 3 : 5)};  // its base
                        int tone = u == 0 ? 6 : (f.p.x > b - 1.5 ? 3 : 5);
                        if (!iron && floor_mod(vv, S.pick(3, 3, 4)) == S.pick(3, 3, 4) - 1) tone -= 1;
                        if (iron && !S.small() && floor_mod(vv, S.px(6)) == S.px(3) && (u == 1 || (f.p.x > b - 2.5 && f.p.x < b - 1.5))) tone = 7;  // rivets
                        return Paint{iron ? kPlate : kBrick, tone};
                    });
                }
                // the cornice: a band of stone (of iron on an iron hall) along the top of the front, under the eaves
                if (fr.x1 - fr.x0 > 0.5)
                    so.box(V3{fr.x0 * T, y1, zc}, V3{fr.x1 * T, y1 + out, zc + S.d(6)}, [iron, &snowed](const Surf& f) -> Paint {
                        if (f.face == Face::top) return snowed(f) ? Paint{kSnow, 7} : Paint{iron ? kPlate : kStonePale, 7};
                        return Paint{iron ? kPlate : kStonePale, f.v > 4.0 ? 7 : (f.v < 1.0 ? 3 : 5)};
                    });
                // the sills of the tall windows
                for (std::size_t i = 0; i < fr.slot.size(); ++i) {
                    if (!fr.window[i]) continue;
                    const double cx = fr.slot[i] * T, half = K.arch_half * T + S.d(2), zt = static_cast<double>(rows_m(w, K.arch_sill));
                    so.box(V3{cx - half, y1, zt - S.pick(1.0, 1.25, 2.0)}, V3{cx + half, y1 + S.pick(0.5, 1.0, 1.25), zt}, stone);
                }
            } else if (v.role == Plan::office) {
                for (std::size_t i = 0; i < fr.slot.size(); ++i) {
                    if (!fr.window[i]) continue;
                    const double cx = fr.slot[i] * T, half = S.pick(4.0, 6.0, 8.0) + S.d(1.5);
                    for (const double sill : {0.75, 2.25}) {
                        if (sill > 1 && v.floors != 2) continue;
                        const double zt = static_cast<double>(rows_m(w, sill));
                        so.box(V3{cx - half, y1, zt - S.pick(1.0, 1.25, 2.0)}, V3{cx + half, y1 + S.pick(0.5, 1.0, 1.25), zt}, stone);
                    }
                }
                // a string course of stone at the top of the office's walls, under its eaves
                so.box(V3{v.x0 * T, y1, (v.zw - 0.1875) * T}, V3{v.x1 * T, y1 + out, (v.zw - 0.0625) * T}, stone);
            }
        }
        if (P.canopy.has) {
            const Plan::Canopy& c = P.canopy;
            Roof r;
            r.kind = Roof::lean_s;
            r.over = S.d(1), r.thick = S.d(2);
            r.x0 = c.x0 * T, r.x1 = c.x1 * T, r.y0 = c.y0 * T, r.y1 = c.y1 * T - r.over;
            r.pitch = (c.z1 - c.z0) / (c.y1 - c.y0);
            r.zw = c.z1 * T;
            add_roof(so, r, [&w](const Surf& f) -> Paint {
                if (f.face == Face::south) return Paint{kIron, f.v > 1.0 ? 5 : 2};
                if (w.snowy) return Paint{kSnow, 7};
                static const int kRidges[4] = {6, 7, 5, 3};
                return Paint{kTin, kRidges[floor_mod(cell(f.u), 4)] - (w.weather >= 2 ? 1 : 0)};
            });
            // its brackets: iron rods from the wall up and out under its front
            for (const double bx : {c.x0 + 0.125, c.x1 - 0.125})
                so.rod(V3{bx * T, c.y0 * T + 0.5, (c.z1 - 0.5) * T}, V3{bx * T, c.y1 * T - S.d(2), c.z0 * T - S.d(1)}, S.pick(0.6, 0.8, 1.0),
                       [](const Surf& f) -> Paint { return Paint{kIron, f.band >= 5 ? 5 : 3}; });
        }
        tag(Part::dress, 0);
    }
    // ---- where roofs meet, and where a roof meets the stack, the lantern or the walls of another volume: lead
    {
        const double near = 2.25;
        const int M = p.M;
        std::vector<std::pair<int, int>> lead;
        const auto slope = [&](int own, int face) { return of[static_cast<std::size_t>(own)].part == Part::roof && face == static_cast<int>(Face::roof); };
        for (int y = -M; y < p.c.h - M; ++y)
            for (int x = -M; x < p.c.w - M; ++x) {
                const int own = so.owner(x, y);
                if (own < 0) continue;
                const Of& a = of[static_cast<std::size_t>(own)];
                if (!slope(own, so.face(x, y))) continue;
                if (S.small() && a.volume == 0) continue;  // (on tiles of 16 a pixel wide: on the part that runs into the main roof)
                bool meets = false;
                const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
                for (int n = 0; n < 4 && !meets; ++n) {
                    const int other = so.owner(nx[n], ny[n]);
                    if (other < 0 || other == own) continue;
                    const Of& b = of[static_cast<std::size_t>(other)];
                    if (b.volume == a.volume) continue;
                    const bool pair = slope(other, so.face(nx[n], ny[n])) || b.part == Part::stack || b.part == Part::lantern || b.part == Part::wall;
                    if (!pair) continue;
                    const V3 pa = so.point(x, y), pb = so.point(nx[n], ny[n]);
                    const double dx = pa.x - pb.x, dy = pa.y - pb.y, dz = pa.z - pb.z;
                    meets = dx * dx + dy * dy + dz * dz <= near * near;
                }
                if (meets) lead.push_back({x, y});
            }
        // (dark, so that it shows on tin as on slate and copper)
        for (const auto& [x, y] : lead) p.put(x, y, kTinDark, 5 - (S.small() ? 1 : 0));
    }
    // ---- light and shadow
    const int n = so.count();
    so.shade(0, n, [&](int shape, int) {
        const Part q = of[static_cast<std::size_t>(shape)].part;
        return q != Part::dress && q != Part::gutter && q != Part::pipe;
    });
    if (front_shade) so.shade_front(0, n, [&](int shape, int face) {
        const Part q = of[static_cast<std::size_t>(shape)].part;
        if (q == Part::dress || q == Part::gutter || q == Part::pipe) return true;
        return face == static_cast<int>(Face::south) && (q == Part::wall || q == Part::stack || q == Part::lantern);
    });
    {
        // what glows at dusk is lit from within: no outline darkens it
        const Canvas before = p.c;
        so.outline(0, n);
        for (std::size_t i = 0; i < p.c.px.size(); ++i)
            if (before.px[i].ramp == kLamp) p.c.px[i] = before.px[i];
    }
    so.shadow(0, n, kThingShade, kThingShade2);
    // (the plume thins out within the room the picture has above the mouth: a stack may rise near the top of it)
    if (s.smoke == 1) {
        const int fy = static_cast<int>(std::floor(mouth_y));
        smoke(S, p, static_cast<int>(std::lround(mouth_x)) - S.px(2), fy, frame, true, fy + p.M - 2);
    }
}

void draw_hall_part(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part != 1) draw_hall(S, p, s, tint, weather, frame, true);
}

// ============================================================ the kind ==

// Does a hall with these choices fit its rectangle: its main hall at the least, with no additions? (Counted in tiles:
// the same at every size, and for every seed. Remembered: it is asked often, of few rectangles.)
bool hall_fits(const Building& b) {
    static std::mutex lock;
    static std::map<std::pair<int, int>, bool> known;  // (by the architecture, and the rectangle with the choices)
    const int storeys = b.storeys == 1 ? 2 : 1, shape = std::clamp(b.shape, 0, 3);
    const std::pair<int, int> key{b.architecture, ((b.w * 64 + b.h) * 3 + storeys) * 4 + shape};
    {
        const std::lock_guard<std::mutex> hold(lock);
        const auto it = known.find(key);
        if (it != known.end()) return it->second;
    }
    Spec sp;
    sp.architecture = b.architecture;
    sp.w = b.w, sp.h = b.h, sp.storeys = storeys, sp.shape = shape;
    bool ok = false;
    Plan P;
    for (int at = 0; at < 4 && !ok; ++at) {
        sp.stack_at = at;
        for (int squeeze = 0; squeeze < 24; ++squeeze) {
            const Fit fit = lay_out(sp, squeeze * 0.125, P);
            if (fit == Fit::ok) ok = true;
            if (fit != Fit::shadow) break;
        }
    }
    const std::lock_guard<std::mutex> hold(lock);
    known[key] = ok;
    return ok;
}

void settle_hall(Building& s, FeatureRng& rng) {
    const bool tall = rng.chance(0.4);
    const int wall = rng.chance(0.65) ? 0 : 1;
    const double r_roof = rng.uniform(), r_shape = rng.uniform();
    const int paint = rng.below(4);
    const bool smoke = rng.chance(0.7);
    const int storeys = s.storeys;
    if (s.storeys < 0) s.storeys = tall ? 1 : 0;
    if (s.wall < 0) s.wall = wall;
    if (s.roof < 0) s.roof = r_roof < 0.55 ? 0 : (r_roof < 0.75 ? 1 : 2);
    if (s.shape < 0) {
        // gable, lantern, sawtooth, a gable to the street, by weights; one that fits (with one storey, if the map left the
        // storeys to the seed and two have no room for it)
        static const double kWeight[4] = {0.3, 0.25, 0.2, 0.25};
        double at = r_shape;
        int want = 3;
        for (int k = 0; k < 4; ++k) {
            if (at < kWeight[k]) {
                want = k;
                break;
            }
            at -= kWeight[k];
        }
        for (int k = 0; k < 4; ++k) {
            Building t = s;
            t.shape = (want + k) % 4;
            if (hall_fits(t)) {
                s.shape = t.shape;
                break;
            }
            if (storeys < 0 && s.storeys == 1) {
                t.storeys = 0;
                if (hall_fits(t)) {
                    s.shape = t.shape, s.storeys = 0;
                    break;
                }
            }
        }
        if (s.shape < 0) s.shape = 0;
    }
    if (s.paint < 0) s.paint = paint;
    if (s.smoke < 0) s.smoke = smoke ? 1 : 0;
}

const char* const kShapeNames[4] = {"gable", "lantern", "sawtooth", "facing"};

// (Counted in tiles: the same at every size.)
std::string refuse_hall(const Scale&, const Building& b) {
    Building t = b;
    if (t.storeys < 0) t.storeys = 0;
    if (t.shape < 0) t.shape = 0;
    if (hall_fits(t)) return "";
    // the height it needs, at its width
    const BuildingKind& kind = hall_kind().info;
    std::string what = "a hall " + std::to_string(b.w) + " x " + std::to_string(b.h);
    if (b.storeys == 1) what += " of two storeys";
    if (b.shape >= 0) what += std::string(b.storeys == 1 ? " and" : "") + " with a roof of shape " + kShapeNames[b.shape];
    for (int h = b.h + 1; h <= kind.max_h; ++h) {
        Building u = t;
        u.h = h;
        if (hall_fits(u)) return what + " needs " + std::to_string(h) + " tiles of height at least for its roof and its stack, and this one has " + std::to_string(b.h);
    }
    for (int wd = b.w + 1; wd <= kind.max_w; ++wd) {
        Building u = t;
        u.w = wd;
        if (hall_fits(u)) return what + " needs " + std::to_string(wd) + " tiles of width at least, and this one has " + std::to_string(b.w);
    }
    return what + " has no room for its roof and its stack in any rectangle a hall may have";
}

std::vector<BuildingOpening> hall_openings(const Scale& S, const Building& s) {
    const Plan P = plan_hall(s);
    const Nums K(P.architecture);
    const double T = S.T;
    const Projection V = standing_view(P.h * T);
    std::vector<BuildingOpening> out;
    const auto foot_of = [&](const Vol& v) { return static_cast<int>(std::lround(V.row(V3{0, v.y1 * T, 0}))); };
    const auto rows = [&](double m) { return static_cast<int>(std::lround(V.rows_up(m * T))); };
    // the door first
    for (const Plan::Front& fr : P.fronts)
        if (fr.door) {
            const int foot = foot_of(P.volumes[static_cast<std::size_t>(fr.volume)]), cx = static_cast<int>(std::lround(P.door * T)), half = static_cast<int>(std::lround(P.door_w * T / 2));
            out.push_back({true, cx - half, foot - rows(P.door_h), cx + half, foot});
        }
    for (const Plan::Front& fr : P.fronts) {
        const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
        const int foot = foot_of(v);
        for (std::size_t i = 0; i < fr.slot.size(); ++i) {
            if (!fr.window[i]) continue;
            const int cx = static_cast<int>(std::lround(fr.slot[i] * T));
            if (v.role == Plan::main) {
                const int half = static_cast<int>(std::lround(K.arch_half * T));
                out.push_back({false, cx - half, foot - rows(v.zw - K.arch_head), cx + half, foot - rows(K.arch_sill)});
            } else if (v.role == Plan::office) {
                const int half = S.pick(4, 6, 8);
                out.push_back({false, cx - half, foot - rows(1.875), cx + half, foot - rows(0.75)});
                if (v.floors == 2) out.push_back({false, cx - half, foot - rows(3.125), cx + half, foot - rows(2.25)});
            } else {
                const int half = S.pick(4, 6, 7);
                out.push_back({false, cx - half, foot - rows(1.5), cx + half, foot - rows(0.75)});
            }
        }
    }
    return out;
}

std::vector<Box> whole(const Scale&, const Building& b) { return {{0, 0, b.w, b.h}}; }
bool hall_moves(const Building& b) { return b.smoke == 1; }

}  // namespace

void draw_hall_checked(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade) {
    draw_hall(S, p, s, tint, weather, frame, front_shade);
}

const Kind& hall_kind() {
    static const Kind kind = {
        {"hall", 5, 5, 16, 12, "a hall of a works: a main hall under a gable, a lantern, a sawtooth or a gable to the street; an office, a lean-to, an entrance block, a "
                               "canopy; tall arched windows; a stack that may smoke"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"brick", "iron"}},
            {"roof", {"tin", "copper", "slate"}},
            {"shape", {"gable", "lantern", "sawtooth", "facing"}},
            {"paint", {"green", "blue", "red", "ochre"}},
            {"smoke", {"no", "yes"}},
        },
        settle_hall,
        refuse_hall,
        draw_hall_part,
        false,
        hall_openings,
        whole,
        hall_moves,
    };
    return kind;
}

}  // namespace spritegen::tiles::building_detail
