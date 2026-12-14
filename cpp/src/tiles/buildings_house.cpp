// Tile generator: houses (see buildings.hpp), each a few volumes on a plan
// grown by a grammar, drawn as solids in the view of houses.
//
// The plan (plan_house) is made in metres from the seed, the rectangle and the
// choices (and the dress of each front, its door, gutters, caps, dormers and a
// second chimney, from the seed and the materials, after the plan is laid
// out): a main block of one or two storeys under its roof (a gable along
// the front, a hip, or a gable facing the front), and as the plan and the
// room allow, wings toward the street (an L, a T, a U) or a tower at a front
// corner; then up to three more parts: a wing behind, an annex on a side (a
// pair of them, mirrored, on a T or a U), a porch at the door, a turret at a
// front corner. Each volume has its own storeys, roof and materials; a lower
// wing's ridge stays under the main ridge and runs into its slope. The rules
// of the grammar are rules of room: what rises above the main block's back
// (its roof, a wing behind) and what stands before its front (wings, a tower,
// a porch) share the height of the rectangle with its depth; what is left of
// the rectangle is garden. Every volume stays inside the rectangle on the
// screen (its ridges, its chimney, the point of a tower), and its shadow
// inside the reach: the depth of the main block and what stands before it
// are the most of the seed's share that keeps them so, found an eighth of a
// metre at a time, so that the rules hold whatever the view.
//
// It is drawn with the solids of solids.hpp: walls whose tops follow their
// roofs, roofs as prisms and slabs, so that the depth plane makes the ridges,
// hips and valleys. A front faces the south, so it is seen straight on: it is
// drawn flat first, in the pixels it shows (its wall, its timber frame, the
// heads over its windows, its windows and its door set into the wall with
// their reveals), and its wall's skin takes it from there. A roof's skin lays
// the courses of its roofing on each slope along the slope's eaves, by where
// each point lies on it.
//
// What stands out of a front is a solid of its own (dress_of): the sills, the
// string courses, the plinths, the steps, a hood or a canopy over the door;
// and of a roof: the caps of its ridges and hips, dormers, gutters and
// downpipes, the chimneys. Where roofs meet, and where a roof meets a chimney
// or the walls of another part, lead is laid along the line where their
// surfaces meet. The roofs (and what stands on them) are shaded by the light
// of the view; the fronts, and what stands out of them, by the light of the
// fronts (front_light in solids.hpp): the view's mirrored in the plane of a
// front, so that a sill, a hood and the eaves throw their shadows down it.
//
// Houses are seen with their tops at a half (standing_view in solids.hpp): a
// run straight back on the ground shows half as long as it is, a height as
// tall as it is, so a tile of the rectangle holds a metre of ground across and
// two metres back, and a round tower stands on an ellipse twice as wide as it
// is deep. Lengths are in metres in the plan (the heights of storeys, the
// pitch, the eaves and the proportions on the ground are the constants
// below), and in pixels of tiles of S.T pixels in the drawing (a metre is a
// tile's width): what is a pixel or two at 32 (frames, sills, beams) is
// chosen for each size, and a house on tiles of 16 is drawn simpler (frames
// of a pixel, no second row of shade under a course of shingles, shutters
// without a middle board). What turns a point, a height or a run on the
// ground into rows of the screen goes through the house's Projection, never
// by hand.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles::building_detail {

namespace {

using Plan = HousePlan;
using Vol = HousePlan::Volume;

// How far a shadow may fall beyond the rectangle (building_reach, in tiles: metres across), less its fringe.
const double kShadowRoom = kBuildingReach / 32.0 - 0.125;
// How far above the main roof a wing behind shows at the least, in tiles of the screen (a wing behind that shows less
// reads as a small peak over the main ridge, and the grammar leaves it out).
const double kBehindShows = kHouseBehindShows;
// A dormer: how far back from the main front it stands on the slope; how far its ridge stays under the ridge of the roof
// it stands on.
const double kDormerBack = 0.125, kDormerUnder = 0.25;
// How far a second chimney stands from the first at the least.
const double kChimneysApart = 1.25;

// Where a draw r (0 to 1) falls among weights: the share of the first k of them, as a threshold to nine places (so
// that the classic weights give the thresholds houses always had: 0.4 and 0.7, 0.34 and 0.68 ...).
template <std::size_t N>
double share_of(const std::array<double, N>& w, std::size_t k) {
    double total = 0, first = 0;
    for (std::size_t i = 0; i < N; ++i) total += w[i], first += i < k ? w[i] : 0.0;
    return total > 0 ? std::round(first / total * 1e9) / 1e9 : 1.0;
}
// Which of the weights a draw r (0 to 1) takes.
template <std::size_t N>
int pick_of(const std::array<double, N>& w, double r) {
    for (std::size_t k = 1; k < N; ++k)
        if (r < share_of(w, k)) return static_cast<int>(k) - 1;
    return static_cast<int>(N) - 1;
}

// The numbers of a house's architecture (see architecture.hpp) as the plan and the drawing use them: the record's, and
// what follows from them. In the classic architecture each is what it was when it was a constant here.
struct Nums {
    const ArchitectureRecord& A;
    int architecture;
    // The pitch of the roofs, the reach of their eaves and their thickness; the top of the walls of one storey, of two.
    double pitch, over, thick, one, two;
    // The pitch of the roofs of towers.
    double tower_pitch;
    // A chimney: its width, its depth, how far it rises above the ridge; how far from a gable end its middle stands.
    double chimney_w, chimney_d, chimney_up, chimney_end;
    // A porch: its width, how far it stands out before the front, the top of its posts.
    double porch_w, porch_deep, porch_top;
    // The proportions on the ground, north and south: the least depth of the main block, and the most (of one storey, of
    // two); how far wings toward the street stand out before it at the least, and how much further they may; how far a
    // wing behind reaches back at the least, and how much further the seed may take it, and how far a lower one may have
    // to reach to show above the main roof before it is made as high as the main block; the least depth of an annex, and
    // how far one may stand back from the front; the top of the walls of an annex at the least.
    double main_least, main_most1, main_most2;
    double wings_out, wings_more;
    double behind_least, behind_more, behind_far;
    double annex_least, annex_back, annex_wall;
    // A dormer: the width of its front between its cheeks, how high its front rises above the slope, how far apart
    // dormers stand in a row.
    double dormer_w, dormer_h, dormer_gap;
    // Heights on a front, up from its foot, in pixels at tiles of 32 (see rows_of): the tops and the bottoms of the
    // windows of the ground floor and of the upper floor; of the slits of a tower; the top of the door; the top of the
    // ground floor; the plinth.
    double low_top, low_bottom, high_top, high_bottom;
    double slit_low_top, slit_low_bottom, slit_high_top, slit_high_bottom;
    double door_top, floor_top, plinth;
    // The places for windows: from one to the next; the wall each needs either side of its middle; the wall a door needs
    // either side of its middle; the stretch of the main front that shows beside a wing at the least, and either side of
    // the wing of a T; how much deeper than a wing is wide the main block must be for a wing as high as it to run into
    // its roof under its ridge.
    double bay, clear, door_clear, stretch, stretch_t, under;
    // Whether shutters fit between two windows; whether a canopy fits over the door under the top of its storey (else
    // the door has a hood).
    bool shutters_fit, canopy_fits;
    Nums(const ArchitectureRecord& a, int number)
        : A(a), architecture(number), pitch(a.house.pitch), over(a.house.eaves), thick(a.house.thick), one(a.house.storey), two(a.house.storey + a.house.upper),
          tower_pitch(a.tower.pitch), chimney_w(a.chimney.w), chimney_d(a.chimney.d), chimney_up(a.chimney.rise), chimney_end(a.chimney.w / 2 + 0.125),
          porch_w(a.porch.width), porch_deep(a.porch.out), porch_top(a.house.door_h + 0.1875),
          main_least(a.main.least), main_most1(a.main.most), main_most2(a.main.two), wings_out(a.wing.out), wings_more(a.wing.more),
          behind_least(a.behind.back), behind_more(a.behind.more), behind_far(a.behind.far), annex_least(a.annex.depth), annex_back(a.annex.back),
          annex_wall(a.house.storey - 0.25), dormer_w(a.dormer.w), dormer_h(a.dormer.h), dormer_gap(a.dormer.gap),
          low_top((a.house.sill + a.house.window_h) * 32.0), low_bottom(a.house.sill * 32.0),
          high_top((a.house.storey + a.upper.sill + a.upper.window_h) * 32.0), high_bottom((a.house.storey + a.upper.sill) * 32.0),
          slit_low_top((a.tower.slit_sill + a.tower.slit_h) * 32.0), slit_low_bottom(a.tower.slit_sill * 32.0),
          slit_high_top((a.house.storey + a.upper.sill + a.tower.slit_h) * 32.0), slit_high_bottom((a.house.storey + a.upper.sill) * 32.0),
          door_top(a.house.door_h * 32.0), floor_top(a.house.storey * 32.0), plinth(a.house.plinth * 32.0),
          bay(a.house.bay), clear(a.house.clear), door_clear(std::max(a.house.clear, a.house.door_w / 2 + 0.0625)), stretch(2 * a.house.clear + 0.5),
          stretch_t(a.house.clear + 0.375), under(std::ceil(0.5 / a.house.pitch * 8.0 - 1e-9) / 8.0),
          shutters_fit(std::max(a.house.window_w, a.upper.window_w) + 0.45 <= a.house.bay + 1e-9), canopy_fits(a.house.door_h + 0.3125 <= a.house.storey + 1e-9) {}
    double storey_top(int storeys) const { return storeys >= 2 ? two : one; }
};

// The numbers of the architecture of that number, made once and kept: the reference stays good.
const Nums& nums_of(int architecture) {
    static std::mutex lock;
    static std::map<int, std::unique_ptr<Nums>> known;
    const std::lock_guard<std::mutex> hold(lock);
    std::unique_ptr<Nums>& n = known[architecture];
    if (!n) n = std::make_unique<Nums>(architecture_record(architecture), architecture);
    return *n;
}

double q8(double v) { return std::round(v * 8.0) / 8.0; }
double down8(double v) { return std::floor(v * 8.0 + 1e-9) / 8.0; }
double down4(double v) { return std::floor(v * 4.0 + 1e-9) / 4.0; }
bool has(const std::vector<int>& parts, int part) { return std::find(parts.begin(), parts.end(), part) != parts.end(); }

// ============================================================ the plan ==

// The rows of the screen that a run up a slope of `pitch` rises, for each metre of it: on a slope that faces the
// south (back, and up), and on one that faces the north (forward, and up: the rows go down the screen where the slope
// is less steep than the view, and up where it is steeper and turned away).
double south_rows(const Projection& V, double pitch) { return V.rows_back(1.0) + V.rows_up(pitch); }
double north_rows(const Projection& V, double pitch) { return V.rows_back(1.0) - V.rows_up(pitch); }

// What a volume's roof rises to (the point of a tower's), in metres.
double ridge_z(const Vol& v) {
    switch (v.top) {
        case Plan::gable_x: return v.zw + v.thick + v.pitch * (v.y1 - v.y0) / 2;
        case Plan::gable_y: return v.zw + v.thick + v.pitch * (v.x1 - v.x0) / 2;
        case Plan::hip: return v.zw + v.thick + v.pitch * std::min(v.x1 - v.x0, v.y1 - v.y0) / 2;
        case Plan::lean_e:
        case Plan::lean_w: return v.zw + v.thick;
        default: return v.zw + v.thick + v.pitch * (v.x1 - v.x0) / 2;
    }
}

// The eaves of a volume's roof: the height of its outer surface over the line of its eaves.
double eaves_z(const Vol& v) {
    if (v.top == Plan::lean_e || v.top == Plan::lean_w) return v.zw + v.thick - v.pitch * (v.x1 - v.x0 + v.over);
    return v.zw + v.thick - v.pitch * v.over;
}

// The top of the cap on a volume's ridge (a lean-to has none; the point of a tower's roof is its own).
double cap_z(const Vol& v) {
    if (v.top == Plan::lean_e || v.top == Plan::lean_w || v.top == Plan::cone) return ridge_z(v);
    return ridge_z(v) + kHouseCapR - kHouseCapSink;
}

// The highest row of the screen that a volume reaches (in tiles of the rectangle, in the view V): the higher of the back
// of its eaves and its ridge with its cap (a gable to the front, a lean-to: the back of its ridge).
double top_row(const Projection& V, const Vol& v) {
    const double back = v.y0 - v.over, middle = (v.y0 + v.y1) / 2;
    switch (v.top) {
        case Plan::gable_y:
        case Plan::lean_e:
        case Plan::lean_w: return V.row(V3{0, back, cap_z(v)});
        default: return std::min(V.row(V3{0, back, eaves_z(v)}), V.row(V3{0, middle, cap_z(v)}));
    }
}

// How far east its shadow reaches, in the light of the view V: the most of x + 0.4 z over its roof.
double east_reach(const Projection& V, const Vol& v) {
    const double east = -V.to_light().x;  // (columns east for each metre up)
    const double X1 = v.x1 + v.over, ze = eaves_z(v), zr = cap_z(v);
    switch (v.top) {
        case Plan::gable_x: return X1 + east * zr;
        case Plan::hip: {
            const double X = v.x1 - v.x0 + 2 * v.over, Y = v.y1 - v.y0 + 2 * v.over;
            return std::max(X1 + east * ze, X1 - std::min(X, Y) / 2 + east * zr);
        }
        case Plan::gable_y: return std::max(X1 + east * ze, (v.x0 + v.x1) / 2 + east * zr);
        case Plan::lean_e: return std::max(v.x0 + east * zr, X1 + east * ze);
        case Plan::lean_w: return v.x1 + east * zr;
        default: return std::max((v.x0 + v.x1) / 2 + east * zr, X1 + east * ze);
    }
}

// How far south its shadow reaches, in the light of the view V: the lowest row of the screen that the shadow of its
// roof falls on (of the front of its eaves, of the front end of a ridge, of a point).
double south_reach(const Projection& V, const Vol& v) {
    const auto row = [&](double y, double z) { return V.row(V.shadow(V3{0, y, z})); };
    const double Y1 = v.y1 + v.over, ze = eaves_z(v), zr = cap_z(v);
    switch (v.top) {
        case Plan::gable_x: return std::max(row(Y1, ze), row((v.y0 + v.y1) / 2, zr));
        case Plan::hip: {
            const double X = v.x1 - v.x0 + 2 * v.over, Y = v.y1 - v.y0 + 2 * v.over;
            return std::max(row(Y1, ze), row(Y1 - std::min(X, Y) / 2, zr));
        }
        case Plan::gable_y:
        case Plan::lean_e:
        case Plan::lean_w: return row(Y1, zr);
        default: return std::max(row(Y1, ze), row((v.y0 + v.y1) / 2, zr));
    }
}

// What the seed and the choices make of a house, before its proportions are laid out.
struct Spec {
    int architecture = 0;
    int w = 5, h = 6;
    int storeys = 1, shape = 0, plan = 0;
    std::vector<int> parts;
    int wall = 0, roof = 0;
    int wing_side = 0, annex_side = 1, tower_side = 0;  // 0 west, 1 east
    bool door_on_wing = false, round = true;
    double f[16] = {};  // how much of the room each proportion takes, 0 to 1 (0: the least)
    // The door set to one side of its front: toward the west (below 0) or the east (above), so much of the bays there
    // are for it on that side (0: where it stands in every house of the classic architecture, in the middle).
    double aside = 0;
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

// Lays a house out as the spec says, its proportions taking the share of the room its fractions give; `squeeze` keeps
// the main block that much further from the east edge (and, on a house that is its own mirror image, from the west),
// so that its shadow stays in the reach. False where it does not fit; why does not matter.
enum class Fit { ok, no, shadow };
Fit lay_out(const Spec& s, double squeeze, Plan& P) {
    P = Plan{};
    P.w = s.w, P.h = s.h, P.plan = s.plan, P.parts = s.parts;
    P.architecture = s.architecture;
    const Nums& K = nums_of(s.architecture);
    const ArchitectureRecord& A = K.A;
    // (a volume of this house, before it is placed: under a roof of the house's pitch, eaves and thickness)
    Vol blank;
    blank.pitch = K.pitch, blank.over = K.over, blank.thick = K.thick;
    // (in the view of houses, in tiles of the rectangle: across, its columns; down it, the ground under it, its front
    // edge at y = H)
    const Projection V = standing_view(s.h);
    const double W = s.w, H = V.ground(0, s.h).y;
    // (the lowest row a shadow may fall on: the reach below the front edge. No house of the classic architecture
    // comes near it; one of tall walls under a steep roof does)
    const double south = s.h + kShadowRoom + 1e-9;
    const bool sym = s.plan == 2 || s.plan == 3;
    const bool behind = has(s.parts, kBehind), annex = has(s.parts, kAnnex), porch = has(s.parts, kPorch), turret = has(s.parts, kTurret);
    if (turret && (sym || s.plan == 4)) return Fit::no;
    if (turret && s.plan == 1 && s.tower_side == s.wing_side) return Fit::no;
    const double zm = K.storey_top(s.storeys);
    // ---- across: the room of the main block, between its annexes and its tower
    double left = K.over, right = W - K.over;
    const double wa = std::max(A.annex.width, down4(A.annex.width + A.annex.wider * s.f[7]));
    if (annex) {
        if (sym) left += wa, right -= wa;
        else if (s.annex_side == 0) left += wa;
        else right -= wa;
    }
    const bool towered = s.plan == 4 || turret;
    const double rt = !towered ? 0.0 : (s.plan == 4 ? down8(A.tower.radius + A.tower.wider * s.f[10]) : A.turret.radius + (s.f[10] < 0.5 ? 0.0 : A.turret.wider));
    if (towered) {
        if (annex && s.annex_side == s.tower_side) return Fit::no;
        if (s.tower_side == 0) left = std::max(left, rt + K.over);
        else right = std::min(right, W - rt - K.over);
    }
    right -= squeeze;
    if (sym) {
        left += squeeze;
        const double m = std::max(left, W - right);
        left = m, right = W - m;
    }
    const double room = right - left;
    const double ww_min = A.wing.width;
    double wm_min = A.main.width;
    if (s.plan == 1) wm_min = ww_min + K.over + K.stretch;
    if (s.plan == 2) wm_min = ww_min + 2 * (K.over + K.stretch_t);
    if (s.plan == 3) wm_min = 2 * (ww_min + K.over) + K.stretch;
    if (room < wm_min - 1e-9) return Fit::no;
    const bool door_on_wing = s.plan == 2 || (s.plan == 1 && s.door_on_wing);
    // ---- what stands before the main block's front: wings, the tower, a porch
    const bool front_wings = s.plan >= 1 && s.plan <= 3;
    double front_min = 0, front_max = 0;
    if (front_wings) front_min = K.wings_out + (porch && door_on_wing ? K.porch_deep : 0.0), front_max = front_min + K.wings_more;
    if (towered) front_min = std::max(front_min, rt);
    if (porch && !door_on_wing) front_min = std::max(front_min, K.porch_deep);
    front_max = std::max(front_max, front_min);
    // the main block, wm wide and dm deep, `front` behind the front edge of the rectangle
    const Plan::Top main_top = s.shape == 0 ? Plan::gable_x : (s.shape == 1 ? Plan::hip : Plan::gable_y);
    const auto main_block = [&](double wm_, double dm_, double front_) {
        Vol v = blank;
        v.role = Plan::main;
        v.top = main_top;
        v.x0 = 0, v.x1 = wm_, v.y1 = H - front_, v.y0 = H - front_ - dm_, v.zw = zm, v.storeys = s.storeys;
        return v;
    };
    // where the chimney stands on the main ridge, north and south (on a gable to the front, along its ridge)
    const auto chimney_y = [&](const Vol& m) { return m.top == Plan::gable_y ? q8(m.y0 + 0.75 + std::max(0.0, (m.y1 - m.y0) - 2.0) * 0.4 * s.f[14]) : (m.y0 + m.y1) / 2; };
    // a tower at the main block's front corner: a storey or so above the main eaves, its point a quarter above the main
    // ridge, its walls half a metre above the main eaves at the least; no higher than lets its point stay on the screen
    // (its walls below 0: there is no room for it)
    const double tower_rise = s.plan == 4 ? A.tower.rise + A.tower.more * s.f[11] : A.turret.rise + A.turret.more * s.f[11];
    const auto tower_of = [&](const Vol& m) {
        Vol t = blank;
        t.role = Plan::tower;
        t.top = s.round ? Plan::cone : Plan::pyramid;
        t.pitch = K.tower_pitch;
        const double cx = s.tower_side == 0 ? m.x0 : m.x1, cy = m.y1;
        t.x0 = cx - rt, t.x1 = cx + rt, t.y0 = cy - rt, t.y1 = cy + rt;
        const double least = std::max(zm + 0.5, std::ceil((ridge_z(m) + 0.25 - K.thick - K.tower_pitch * rt) * 8.0 - 1e-9) / 8.0);
        const double most = down8(V.height_of_rows(V.row(V3{0, cy, 0})) - K.thick - K.tower_pitch * rt);
        t.zw = least > most + 1e-9 ? -1.0 : std::min(std::max(down8(zm + tower_rise), least), most);
        t.storeys = t.zw >= K.two ? 2 : 1;
        t.wall = s.wall, t.roof = s.roof;
        return t;
    };
    // the main block: as wide as the room, or a little less (a garden at its side); a quarter of a metre at a time, so
    // that its middle is on an eighth. A gable to the front rises with its width: no wider than lets the back of its
    // ridge stay on the screen over the least of the main block and of what stands before it, and with it the top of
    // its chimney and the point of its tower, which rise with the ridge (in the classic architecture the ridge alone
    // decides: they have room where it has); and no wider than lets the shadow of its ridge fall within the reach to
    // the south.
    const auto gable_shows = [&](double wide) {
        const Vol m = main_block(wide, K.main_least, front_min);
        if (top_row(V, m) < -1e-9 || south_reach(V, m) > south) return false;
        if (V.row(V3{0, chimney_y(m) - K.chimney_d / 2, ridge_z(m) + K.chimney_up}) < -0.5) return false;
        return !towered || tower_of(m).zw >= 0;
    };
    double wm = std::max(down4(wm_min + 0.24), down4(room - std::min(room - wm_min, A.main.garden) * s.f[0]));
    if (s.shape == 2)
        while (wm > wm_min - 1e-9 && !gable_shows(wm)) wm -= 0.25;
    if (wm > room + 1e-9 || wm < wm_min - 1e-9) return Fit::no;
    const double mx0 = sym ? (W - wm) / 2 : left + down8((room - wm) * s.f[1]), mx1 = mx0 + wm;
    // ---- the wings toward the street: how wide, how high
    double ww = 0;
    if (s.plan == 1) ww = down4(std::min(ww_min + A.wing.wider * s.f[3], wm - K.over - K.stretch));
    if (s.plan == 2) ww = down4(std::min(ww_min + A.wing.wider * s.f[3], wm - 2 * (K.over + K.stretch_t)));
    if (s.plan == 3) ww = down8(std::min(ww_min + std::max(0.0, A.wing.wider - 0.25) * s.f[3], (wm - K.stretch) / 2 - K.over));
    if (front_wings && ww < ww_min - 1e-9) return Fit::no;
    const int wing_storeys = s.storeys == 2 && s.f[4] < A.wing.lower ? 1 : s.storeys;
    const double zw_wing = K.storey_top(wing_storeys);
    // ---- down the rectangle: the main block, a wing behind it, what stands before its front, a garden behind. Each
    // stays inside the rectangle on the screen: the highest row it reaches (the back of its eaves or of a ridge) on it.
    double wb = 0;
    int behind_storeys = s.storeys == 2 && s.f[4] < A.behind.lower ? 1 : s.storeys;
    const double reach_least = down8(K.behind_least + K.behind_more * s.f[6]);
    // the wing behind a main block, reaching `reach` behind it: its gable to the back, its ridge running into the main
    // roof (a gable to the front: into its back)
    const auto behind_block = [&](const Vol& m, double reach) {
        Vol v = blank;
        v.role = Plan::behind;
        v.top = Plan::gable_y;
        v.x0 = 0, v.x1 = wb, v.y0 = m.y0 - reach, v.y1 = s.shape == 2 ? m.y0 + 0.5 : (m.y0 + m.y1) / 2;
        v.zw = K.storey_top(behind_storeys), v.storeys = behind_storeys;
        return v;
    };
    // how far back it reaches: the seed's way, and far enough for its roof to show kBehindShows above the main roof, so
    // that it reads as a wing and not as a small peak over the main ridge (the rows it rises grow with its reach, as the
    // view has it)
    const auto reach_for = [&](const Vol& m) {
        const double need = V.run_of_rows(top_row(V, behind_block(m, 0)) - top_row(V, m) + kBehindShows);
        return std::max(reach_least, std::ceil(need * 8.0 - 1e-9) / 8.0);
    };
    if (behind) {
        wb = down4(std::min(A.behind.width + A.behind.wider * s.f[5], wm - 1.0));
        if (wb < A.behind.width - 0.25 - 1e-9) return Fit::no;
        // (a lower one that would have to reach back further than K.behind_far is as high as the main block)
        if (behind_storeys < s.storeys && reach_for(main_block(wm, K.main_least, front_min)) > K.behind_far) behind_storeys = s.storeys;
    }
    // where the chimney stands on the main ridge, east and west (a third of the way along, two thirds, a quarter, three
    // quarters, or at a gable end; on the axis of a house that is its own mirror image, and within the ridge of a hip)
    const auto chimney_x = [&](const Vol& m) {
        const double mid = (m.x0 + m.x1) / 2;
        if (m.top == Plan::gable_y || sym) return mid;
        const int at = static_cast<int>(s.f[14] * 5);
        static const double kAlong[5] = {1.0 / 3, 2.0 / 3, 0.25, 0.75, 0.0};
        double x = at == 4 ? (s.f[1] < 0.5 ? m.x0 + K.chimney_end : m.x1 - K.chimney_end) : m.x0 + wm * kAlong[at];
        if (m.top == Plan::hip) {
            const double half = std::max(0.0, (m.x1 - m.x0) / 2 - (m.y1 - m.y0) / 2);
            x = std::clamp(x, mid - std::max(0.0, half - 0.25), mid + std::max(0.0, half - 0.25));
        }
        return std::round(x * 16) / 16;
    };
    // the wing behind stands at an end of the main block or in its middle (on the axis of a house that is its own
    // mirror image), its eaves within the main block's walls: they would show beside them, under the main eaves
    const double behind_pos = sym ? 0.5 : (s.f[15] < 0.34 ? 0.0 : (s.f[15] < 0.67 ? 0.5 : 1.0));
    const double behind_x0 = sym ? W / 2 - wb / 2 : mx0 + K.over + down8((wm - wb - 2 * K.over) * behind_pos);
    // with the main block dm deep and `front` behind the front edge: do it, its chimney, a tower and the wing behind
    // stay inside the rectangle on the screen, and their shadows inside the reach? (The rest of the parts only ask
    // for room the main block leaves, so that fewer parts never fit worse.)
    struct Trial {
        bool on_screen = true, in_reach = true;
    };
    const auto trial = [&](double dm_, double front_) {
        Trial r;
        Vol m = main_block(wm, dm_, front_);
        m.x0 = mx0, m.x1 = mx1;
        const double reach = W + kShadowRoom + 1e-9;
        const V3 chimney{chimney_x(m), chimney_y(m), ridge_z(m) + K.chimney_up};
        r.on_screen = top_row(V, m) >= -1e-9 && V.row(V3{chimney.x, chimney.y - K.chimney_d / 2, chimney.z}) >= -0.5 && south_reach(V, m) <= south;
        r.in_reach = east_reach(V, m) <= reach && chimney.x + K.chimney_w / 2 - V.to_light().x * chimney.z <= reach;
        if (towered) {
            const Vol t = tower_of(m);
            r.on_screen = r.on_screen && t.zw >= 0;
            r.in_reach = r.in_reach && (t.zw < 0 || east_reach(V, t) <= reach);
        }
        if (behind) {
            Vol b = behind_block(m, reach_for(m));
            b.x0 = behind_x0, b.x1 = behind_x0 + wb;
            r.on_screen = r.on_screen && top_row(V, b) >= -1e-9;
            r.in_reach = r.in_reach && east_reach(V, b) <= reach;
        }
        return r;
    };
    const auto fits = [&](double dm_, double front_) {
        const Trial t = trial(dm_, front_);
        return t.on_screen && t.in_reach;
    };
    // (a wing as high as the main block runs into its roof under its ridge only where it is narrower than it is deep)
    double dm_min = K.main_least;
    if (front_wings && wing_storeys == s.storeys && s.shape != 2) dm_min = std::max(dm_min, ww + K.under);
    if (behind && behind_storeys == s.storeys && s.shape != 2) dm_min = std::max(dm_min, wb + K.under);
    if (towered && behind) {
        // (a tower at the end where the wing behind runs into the main roof stands clear of it: the main block is deep
        // enough for both. In the classic architecture it always is)
        const double cx = s.tower_side == 0 ? mx0 : mx1;
        if (behind_x0 < cx + rt && cx - rt < behind_x0 + wb) dm_min = std::max(dm_min, s.shape == 2 ? rt + 0.5 : 2 * rt);
    }
    const double dm_max = s.storeys == 2 ? K.main_most2 : K.main_most1;
    if (dm_min > dm_max) return Fit::no;
    {
        // (where even the least of it casts its shadow out of the reach, the house is squeezed west, and tried again)
        const Trial least = trial(dm_min, front_min);
        if (!least.on_screen) return Fit::no;
        if (!least.in_reach) return Fit::shadow;
    }
    // the main block's depth: a share of the room there is for it, an eighth of a metre at a time (room beyond what the
    // share can take is not looked for)
    const double share = 0.55 + 0.45 * s.f[2];
    double room_dm = 0;
    while (room_dm * share < dm_max - dm_min && fits(dm_min + room_dm + 0.125, front_min)) room_dm += 0.125;
    const double dm = dm_min + down8(std::min(dm_max - dm_min, room_dm * share));
    // what stands before its front takes what is left, up to its most; the rest is a garden behind
    double front = front_min;
    while (front + 0.125 <= front_max + 1e-9 && fits(dm, front + 0.125)) front += 0.125;
    const double reach_back = behind ? reach_for(main_block(wm, dm, front)) : 0.0;
    const double ym1 = H - front, ym0 = ym1 - dm;
    // ---- the main block
    Vol m = blank;
    m.role = Plan::main;
    m.top = main_top;
    m.x0 = mx0, m.x1 = mx1, m.y0 = ym0, m.y1 = ym1, m.zw = zm, m.storeys = s.storeys;
    m.wall = s.wall, m.roof = s.roof;
    m.mirror = sym ? 0 : -1;
    P.volumes.push_back(m);
    const double zr_m = ridge_z(m);
    // ---- wings toward the street: their gables to the street, their ridges running back under the main ridge
    const double wing_back = s.shape == 2 ? ym1 - 0.5 : (ym0 + ym1) / 2;
    const auto add_wing = [&](double x0, double x1, double y1) {
        Vol v = blank;
        v.role = Plan::wing;
        v.top = Plan::gable_y;
        v.x0 = x0, v.x1 = x1, v.y0 = wing_back, v.y1 = y1, v.zw = zw_wing, v.storeys = wing_storeys;
        v.wall = s.wall, v.roof = s.roof;
        P.volumes.push_back(v);
        return ridge_z(v) <= zr_m - 0.25 + 1e-9;
    };
    if (s.plan == 1) {
        const double x0 = s.wing_side == 0 ? mx0 : mx1 - ww;
        if (!add_wing(x0, x0 + ww, H - (porch && door_on_wing ? K.porch_deep : 0.0))) return Fit::no;
    } else if (s.plan == 2) {
        if (!add_wing(W / 2 - ww / 2, W / 2 + ww / 2, H - (porch ? K.porch_deep : 0.0))) return Fit::no;
        P.volumes.back().mirror = static_cast<int>(P.volumes.size()) - 1;
    } else if (s.plan == 3) {
        const int a = static_cast<int>(P.volumes.size());
        if (!add_wing(mx0, mx0 + ww, H) || !add_wing(mx1 - ww, mx1, H)) return Fit::no;
        P.volumes[static_cast<std::size_t>(a)].mirror = a + 1;
        P.volumes[static_cast<std::size_t>(a) + 1].mirror = a;
    }
    // ---- a tower, or a turret, at a front corner: its middle on the corner, its point above the main ridge
    if (towered) {
        const Vol t = tower_of(m);
        if (t.zw < 0) return Fit::no;
        P.volumes.push_back(t);
    }
    // ---- annexes: lower, against a side; under a lean-to where it fits below the main eaves, else a gable of its own
    if (annex) {
        const double da = std::max(K.annex_least, std::min(down8(dm * (0.6 + 0.4 * s.f[8])), dm));
        const double back_set = s.f[13] < 0.5 ? 0.0 : K.annex_back;
        const double ya1 = ym1 - back_set, ya0 = std::max(ym0, ya1 - da);
        if (ya1 - ya0 < K.annex_least - 1e-9) return Fit::no;
        const double zhi = zm - 0.25, low = zhi - K.pitch * wa;
        const bool lean = low >= K.annex_wall - 1e-9 && s.f[9] < A.annex.lean;
        const int a = static_cast<int>(P.volumes.size());
        for (const int side : {0, 1}) {
            if (!sym && side != s.annex_side) continue;
            Vol v = blank;
            v.role = Plan::annex;
            v.x0 = side == 0 ? mx0 - wa : mx1, v.x1 = side == 0 ? mx0 : mx1 + wa;
            v.y0 = ya0, v.y1 = ya1;
            v.wall = s.wall, v.roof = s.roof;
            if (lean) {
                v.top = side == 0 ? Plan::lean_w : Plan::lean_e;
                v.zw = zhi;
            } else {
                v.top = Plan::gable_x;
                v.zw = down8(K.annex_wall + 0.25 * s.f[9]);
                // its ridge under the main roof where it runs into it
                if (ridge_z(v) > zr_m - 0.25) {
                    v.y0 = std::max(v.y0, v.y1 - std::max(K.annex_least, down8((zr_m - 0.25 - v.zw - K.thick) / K.pitch * 2)));
                    if (ridge_z(v) > zr_m - 0.25 + 1e-9) return Fit::no;
                }
            }
            P.volumes.push_back(v);
        }
        if (sym) {
            P.volumes[static_cast<std::size_t>(a)].mirror = a + 1;
            P.volumes[static_cast<std::size_t>(a) + 1].mirror = a;
        }
    }
    // ---- a wing behind: its gable to the back, its ridge running into the main roof
    if (behind) {
        Vol v = behind_block(m, reach_back);
        v.x0 = behind_x0, v.x1 = behind_x0 + wb;
        v.wall = s.wall, v.roof = s.roof;
        if (sym) v.mirror = static_cast<int>(P.volumes.size());
        P.volumes.push_back(v);
        if (ridge_z(v) > zr_m - 0.25 + 1e-9) return Fit::no;
    }
    // ---- the fronts that show, and the door
    std::vector<std::pair<double, double>> before;  // what stands before the main front
    for (const Vol& v : P.volumes) {
        if (v.role == Plan::wing) before.push_back({v.x0 - K.over - 0.0625, v.x1 + K.over + 0.0625});
        if (v.role == Plan::tower) before.push_back({v.x0 - K.over - 0.0625, v.x1 + K.over + 0.0625});
    }
    std::vector<std::pair<double, double>> main_spans = spans_of(mx0, mx1, before);
    double door = 0, aside = 0;  // (and where it would stand, set to one side)
    bool to_side = false;
    int door_volume = 0;
    if (door_on_wing) {
        for (std::size_t k = 0; k < P.volumes.size(); ++k)
            if (P.volumes[k].role == Plan::wing) {
                door_volume = static_cast<int>(k);
                door = (P.volumes[k].x0 + P.volumes[k].x1) / 2;
                break;
            }
    } else {
        // the main front: its middle where it shows whole, else the middle of the widest span that shows
        if (main_spans.empty()) return Fit::no;
        const double middle = (mx0 + mx1) / 2;
        std::pair<double, double> best = main_spans[0];
        for (const auto& sp : main_spans)
            if (sp.second - sp.first > best.second - best.first) best = sp;
        door = middle - K.door_clear >= best.first - 1e-9 && middle + K.door_clear <= best.second + 1e-9 ? middle : q8((best.first + best.second) / 2 - 0.0625);
        if (door - K.door_clear < best.first - 1e-9 || door + K.door_clear > best.second + 1e-9) return Fit::no;
        // set to one side, where the house has it so: whole bays toward an end of its span, as far as the wall the door
        // needs either side of it lets it go (the other way, where that end has no room for it)
        if (s.aside != 0 && !sym) {
            const int most_w = static_cast<int>(std::floor((door - K.door_clear - best.first) / K.bay + 1e-9));
            const int most_e = static_cast<int>(std::floor((best.second - K.door_clear - door) / K.bay + 1e-9));
            const bool east = s.aside > 0 ? most_e > 0 || most_w <= 0 : !(most_w > 0 || most_e <= 0);
            const int most = east ? most_e : most_w;
            to_side = most > 0;
            if (to_side) aside = door + (east ? 1 : -1) * std::clamp(static_cast<int>(std::ceil(std::fabs(s.aside) * most - 1e-9)), 1, most) * K.bay;
        }
    }
    // a porch before a door at `at`: a roof on two posts, its gable to the street; within the front it stands before,
    // its eaves clear of anything beside it (false where it is not)
    const auto porch_at = [&](double at, Vol& v) {
        const Vol& dv = P.volumes[static_cast<std::size_t>(door_volume)];
        v = blank;
        v.role = Plan::porch;
        v.top = Plan::gable_y;
        v.x0 = at - K.porch_w / 2, v.x1 = at + K.porch_w / 2;
        v.y0 = dv.y1 - 0.25, v.y1 = dv.y1 + K.porch_deep;
        v.zw = K.porch_top;
        v.wall = 3, v.roof = s.roof;
        if (sym) v.mirror = static_cast<int>(P.volumes.size());
        if (v.x0 - K.over < dv.x0 - 1e-9 || v.x1 + K.over > dv.x1 + 1e-9 || v.y1 > H + 1e-9) return false;
        for (const Vol& o : P.volumes)
            if ((o.role == Plan::wing || o.role == Plan::tower) && &o != &dv && o.x0 - K.over < v.x1 + K.over && v.x0 - K.over < o.x1 + K.over && o.y1 > dv.y1) return false;
        return true;
    };
    {
        // (the door to one side only where a porch before it has room there too)
        Vol v;
        if (to_side && (!porch || porch_at(aside, v))) door = aside, P.aside = true;
    }
    P.door = door;
    // ---- a porch before the door
    if (porch) {
        Vol v;
        if (!porch_at(door, v)) return Fit::no;
        P.volumes.push_back(v);
    }
    // ---- the chimney: on the main ridge, or at a gable end
    {
        Plan::Chimney c;
        c.volume = 0;
        const double z = zr_m;
        c.foot = z - 0.5, c.top = z + K.chimney_up;
        c.x = chimney_x(m), c.y = chimney_y(m);  // on the ridge
        P.chimneys.push_back(c);
    }
    // ---- everything inside the rectangle on the screen, and its shadow inside the reach
    bool shade_out = false;
    for (const Vol& v : P.volumes) {
        const bool round_top = v.top == Plan::cone || v.top == Plan::pyramid;
        const double X0 = round_top ? v.x0 - K.over : (v.role == Plan::porch ? v.x0 - K.over : v.x0 - K.over);
        const double X1 = v.x1 + K.over;
        if (X0 < -1e-9 || X1 > W + 1e-9 || top_row(V, v) < -1e-9 || v.y1 > H + 1e-9) return Fit::no;
        if (south_reach(V, v) > south) return Fit::no;
        if (east_reach(V, v) > W + kShadowRoom + 1e-9) shade_out = true;
    }
    for (const Plan::Chimney& c : P.chimneys) {
        if (V.row(V3{c.x, c.y - K.chimney_d / 2, c.top}) < -0.5) return Fit::no;
        if (V.row(V.shadow(V3{c.x, c.y + K.chimney_d / 2, c.top})) > south) return Fit::no;
        if (c.x + K.chimney_w / 2 - V.to_light().x * c.top > W + kShadowRoom) shade_out = true;
    }
    if (shade_out) return Fit::shadow;
    // ---- the fronts: where each volume's windows may go. The main front's ground floor shows between what stands
    // before it; its upper floor (of two storeys) also above what is lower than the sills of its windows.
    const auto add_front = [&](int volume, double x0, double x1, bool with_door, int floors) {
        Plan::Front f;
        f.volume = volume;
        f.x0 = x0, f.x1 = x1;
        f.door = with_door;
        f.floors = floors;
        // (laid out about the door where the door is under it, so that the upper windows stand over the lower ones)
        f.axis = with_door || (volume == door_volume && door > x0 + K.door_clear && door < x1 - K.door_clear) ? door : down8((x0 + x1) / 2);
        P.fronts.push_back(f);
    };
    std::vector<std::pair<double, double>> upper_spans;
    if (s.storeys == 2) {
        const double sill = K.high_bottom / 32.0 - 0.125;
        std::vector<std::pair<double, double>> over;
        for (const Vol& v : P.volumes) {
            if (v.role == Plan::tower) over.push_back({v.x0 - K.over - 0.0625, v.x1 + K.over + 0.0625});
            if (v.role == Plan::wing || v.role == Plan::porch) {
                // a gable to the street rises above the sills where it is within d of its ridge
                const double xc = (v.x0 + v.x1) / 2, d = (ridge_z(v) - sill) / v.pitch;
                if (d > 0) over.push_back({std::max(v.x0 - K.over, xc - d) - 0.0625, std::min(v.x1 + K.over, xc + d) + 0.0625});
            }
        }
        upper_spans = spans_of(mx0, mx1, over);
    }
    const auto same = [](const std::pair<double, double>& a, const std::pair<double, double>& b) { return std::fabs(a.first - b.first) < 1e-9 && std::fabs(a.second - b.second) < 1e-9; };
    // the door's front first
    if (door_on_wing) add_front(door_volume, P.volumes[static_cast<std::size_t>(door_volume)].x0, P.volumes[static_cast<std::size_t>(door_volume)].x1, true, 3);
    for (const auto& sp : main_spans) {
        bool both = s.storeys != 2;
        for (const auto& u : upper_spans) both = both || same(u, sp);
        add_front(0, sp.first, sp.second, !door_on_wing && door > sp.first && door < sp.second, both ? 3 : 1);
    }
    for (const auto& u : upper_spans) {
        bool known = false;
        for (const auto& sp : main_spans) known = known || same(u, sp);
        if (!known) add_front(0, u.first, u.second, false, 2);
    }
    if (!door_on_wing) {
        // (the span with the door first)
        for (std::size_t k = 0; k < P.fronts.size(); ++k)
            if (P.fronts[k].door) std::rotate(P.fronts.begin(), P.fronts.begin() + static_cast<long>(k), P.fronts.begin() + static_cast<long>(k) + 1);
    }
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        if (static_cast<int>(k) == door_volume && door_on_wing) continue;
        if (v.role == Plan::wing || v.role == Plan::annex || v.role == Plan::tower) add_front(static_cast<int>(k), v.x0, v.x1, false, 3);
    }
    // what is the mirror image of what, on a house that is its own
    P.symmetric = sym && !turret;
    P.axis = W / 2;
    if (P.symmetric)
        for (std::size_t a = 0; a < P.fronts.size(); ++a)
            for (std::size_t b = 0; b < P.fronts.size(); ++b) {
                const Plan::Front &fa = P.fronts[a], &fb = P.fronts[b];
                const int va = fa.volume, vb = fb.volume;
                const int mirror = P.volumes[static_cast<std::size_t>(va)].mirror;
                if ((mirror == vb || (va == vb && va == 0)) && fa.floors == fb.floors && std::fabs(fa.x0 + fb.x1 - W) < 1e-9 && std::fabs(fa.x1 + fb.x0 - W) < 1e-9)
                    P.fronts[a].mirror = static_cast<int>(b);
            }
    return Fit::ok;
}

// How often a house of an architecture would take a kind of addition before the others (0: never).
double often_of(const ArchitectureRecord& A, int part) {
    return part == kBehind ? A.behind.often : (part == kAnnex ? A.annex.often : (part == kPorch ? A.porch.often : A.turret.often));
}

// The additions a plan may take in an architecture, in the order the grammar tries them (a house that is its own
// mirror image and one with a tower take no turret).
std::vector<int> candidates(int architecture, int plan) {
    const ArchitectureRecord& A = nums_of(architecture).A;
    std::vector<int> c;
    for (const int part : {kBehind, kAnnex, kPorch, kTurret})
        if (!(part == kTurret && plan >= 2) && often_of(A, part) > 0) c.push_back(part);
    return c;
}

// Does a house with these choices fit, with `parts`, for some choice of its sides, at the least of its proportions?
bool fits_parts(int architecture, int w, int h, int storeys, int shape, int plan, const std::vector<int>& parts) {
    Spec s;
    s.architecture = architecture;
    s.w = w, s.h = h, s.storeys = storeys, s.shape = shape, s.plan = plan, s.parts = parts;
    Plan P;
    const auto fits = [&]() {
        for (int sides = 0; sides < (plan == 1 ? 16 : 8); ++sides) {
            s.wing_side = sides & 1, s.annex_side = (sides >> 1) & 1, s.tower_side = (sides >> 2) & 1, s.door_on_wing = (sides >> 3) & 1;
            for (int squeeze = 0; squeeze < 24; ++squeeze) {
                const Fit fit = lay_out(s, squeeze * 0.125, P);
                if (fit == Fit::ok) return true;
                if (fit == Fit::no) break;
            }
        }
        return false;
    };
    // (the roof of a tower or a turret is a cone or a pyramid, as the seed has it: the pyramid has a cap on its point
    // and reaches a little higher, so a house with one fits where it fits either way)
    if (!fits()) return false;
    if (plan != 4 && !has(parts, kTurret)) return true;
    s.round = false;
    return fits();
}

// How many additions fit (-1: not even the plan fits). (Remembered: it is asked often, of few rectangles.)
int room_for(int architecture, int w, int h, int storeys, int shape, int plan) {
    static std::mutex lock;
    static std::map<std::pair<int, int>, int> known;  // (by the architecture, and the rectangle with the choices)
    const std::pair<int, int> key{architecture, ((((w * 32 + h) * 3 + storeys) * 3 + shape) * 5) + plan};
    {
        const std::lock_guard<std::mutex> hold(lock);
        const auto it = known.find(key);
        if (it != known.end()) return it->second;
    }
    const std::vector<int> c = candidates(architecture, plan);
    const int n = static_cast<int>(c.size());
    // (a house may be settled with any number of additions up to this one, and is laid out with that many: so it is
    // the most for which that number, and every number below it, fits in some set. In the classic architecture fewer
    // additions never fit worse; in another, an annex may make the main block narrow enough for its roof to fit)
    int best = -1;
    for (int count = 0; count <= std::min(n, 3); ++count) {
        bool some = false;
        for (int mask = 0; mask < (1 << n) && !some; ++mask) {
            if (std::popcount(static_cast<unsigned>(mask)) != count) continue;
            std::vector<int> parts;
            for (int k = 0; k < n; ++k)
                if (mask & (1 << k)) parts.push_back(c[static_cast<std::size_t>(k)]);
            some = fits_parts(architecture, w, h, storeys, shape, plan, parts);
        }
        if (!some) break;
        best = count;
    }
    const std::lock_guard<std::mutex> hold(lock);
    known[key] = best;
    return best;
}

// The most additions that fit with the choices given (-1 left to the seed, which may then choose so that they fit).
int best_room(int architecture, int w, int h, int storeys, int shape, int plan) {
    int best = -1;
    for (int st = 1; st <= 2; ++st) {
        if (storeys >= 0 && st != storeys) continue;
        for (int sh = 0; sh < 3; ++sh) {
            if (shape >= 0 && sh != shape) continue;
            for (int pl = 0; pl < 5; ++pl) {
                if (plan >= 0 && pl != plan) continue;
                best = std::max(best, room_for(architecture, w, h, st, sh, pl));
                if (best >= 3) return best;
            }
        }
    }
    return best;
}

}  // namespace

HousePlan plan_house(const Building& b) {
    FeatureRng rng(b.seed, salt("house_plan"));
    const Nums& K = nums_of(b.architecture);
    const ArchitectureRecord& A = K.A;
    Spec s;
    s.architecture = b.architecture;
    s.w = b.w, s.h = b.h;
    s.storeys = b.storeys == 1 ? 2 : 1;
    s.shape = std::clamp(b.shape, 0, 2);
    s.plan = std::clamp(b.plan, 0, 4);
    s.wall = std::clamp(b.wall, 0, 3);
    s.roof = std::clamp(b.roof, 0, 3);
    // every draw in a fixed order, whatever is made of it
    double f[16];
    for (double& v : f) v = rng.uniform();
    const int wing_side = rng.below(2), annex_side = rng.below(2), tower_side = rng.below(2);
    const bool door_on_wing = rng.chance(A.wing.door), round = rng.chance(A.tower.round);
    const uint64_t order = rng.next();
    const uint64_t looks = rng.next();
    const int adds = std::clamp(b.adds, 0, 3);
    // (what the classic architecture has not is by draws of its own, so that every other draw stays where it was: a
    // door set to one side, pairs, a third chimney)
    const auto own_draw = [&](int which) { return static_cast<double>(hash3(looks, which, 0xa51de) >> 11) * 0x1.0p-53; };
    const bool door_aside = s.plan != 2 && s.plan != 3 && pick_of(A.weight.front, own_draw(0)) == 1;
    const double aside_west = own_draw(1), aside_far = own_draw(2);
    const double aside = door_aside ? (aside_west < 0.5 ? -1.0 : 1.0) * (0.25 + 0.75 * aside_far) : 0.0;
    // the additions in an order of the seed; the first set of `adds` of them that fits, its sides as the seed says
    // where they fit, else the other way round; its proportions as the seed says, or less where they do not fit
    std::vector<int> c = candidates(s.architecture, s.plan);
    for (std::size_t k = c.size(); k > 1; --k) std::swap(c[k - 1], c[static_cast<std::size_t>(hash3(order, static_cast<int64_t>(k), 1) % k)]);
    // (the kinds its architecture leans away from come after the others, as often as it says: never, in the classic one)
    std::stable_partition(c.begin(), c.end(), [&](int part) { return static_cast<double>(hash3(order, part, 0xadd5) >> 11) * 0x1.0p-53 < often_of(A, part); });
    const int n = static_cast<int>(c.size());
    // the sets of `want` additions, those that hold the seed's first additions first
    const auto sets_of = [&](int want) {
        std::vector<std::vector<int>> sets;
        for (int mask = 0; mask < (1 << n); ++mask) {
            if (std::popcount(static_cast<unsigned>(mask)) != want) continue;
            std::vector<int> parts;
            for (int k = 0; k < n; ++k)
                if (mask & (1 << k)) parts.push_back(c[static_cast<std::size_t>(k)]);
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
    // the fractions as the seed has them, then less of the room, and at last the least of everything (as the room the
    // choices were settled by was counted: a set of `adds` additions fits so)
    const auto shared = [&](double share) {
        for (int k = 0; k < 16; ++k) s.f[k] = f[k];
        for (const int k : {0, 2, 3, 5, 6, 7, 8, 10, 11}) s.f[k] = f[k] * share;
        if (share == 0.0)
            for (double& v : s.f) v = 0;
        s.aside = aside * share;
    };
    Plan P;
    bool done = false;
    for (int want = std::min(adds, n); want >= 0 && !done; --want)
        for (const std::vector<int>& parts : sets_of(want)) {
            for (int flip = 0; flip < 16 && !done; ++flip) {
                s.parts = parts;
                s.wing_side = wing_side ^ (flip & 1), s.annex_side = annex_side ^ ((flip >> 1) & 1), s.tower_side = tower_side ^ ((flip >> 2) & 1);
                s.door_on_wing = door_on_wing ^ (((flip >> 3) & 1) != 0), s.round = round;
                for (const double share : {1.0, 0.5, 0.25, 0.0}) {
                    shared(share);
                    for (int squeeze = 0; squeeze < 24; ++squeeze) {
                        const Fit fit = lay_out(s, squeeze * 0.125, P);
                        if (fit == Fit::ok) {
                            done = true;
                            break;
                        }
                        if (fit == Fit::no) break;
                    }
                    if (done) break;
                }
            }
            if (done) break;
        }
    if (!done) {
        // nothing fits (a rectangle the kind's sizes refuse): a block as small as it comes
        s.parts.clear();
        s.plan = 0;
        for (double& v : s.f) v = 0;
        for (int squeeze = 0; squeeze < 24 && lay_out(s, squeeze * 0.125, P) == Fit::shadow; ++squeeze) {
        }
    }
    if (P.volumes.empty()) {
        // (not even that: a rectangle that takes no house of this architecture at all, which check_building refuses.
        // Whoever asks for its plan all the same gets a bare block under a roof, without a front)
        P = Plan{};
        P.w = s.w, P.h = s.h, P.architecture = s.architecture;
        Vol m;
        m.pitch = K.pitch, m.over = K.over, m.thick = K.thick;
        m.role = Plan::main, m.top = Plan::gable_x;
        const double W = s.w, H = standing_view(s.h).ground(0, s.h).y, inset = std::min(K.over, W / 4);
        m.x0 = inset, m.x1 = W - inset, m.y1 = H, m.y0 = H - std::min(K.main_least, H / 2);
        m.zw = K.storey_top(1), m.storeys = 1;
        m.wall = s.wall, m.roof = s.roof;
        P.volumes.push_back(m);
        P.axis = W / 2, P.door = W / 2;
    }
    P.pairs = own_draw(3) < A.house.pairs;
    // ---- the materials of the parts: the main block's, or now and then their own
    FeatureRng mat(looks, salt("house_materials"));
    for (std::size_t k = 1; k < P.volumes.size(); ++k) {
        Vol& v = P.volumes[k];
        const double r1 = mat.uniform(), r2 = mat.uniform();
        if (v.role == Plan::wing || v.role == Plan::behind) {
            if (r1 < A.parts.wing_stone && (s.wall == 0 || s.wall == 3)) v.wall = 1;  // a stone wing on a house of timber or boards
        } else if (v.role == Plan::annex) {
            if (r1 < A.parts.annex_boards) v.wall = 3;              // a lean-to or an annex of boards
            if (r2 < A.parts.annex_shakes && v.roof != 3) v.roof = 0;  // under shakes
        } else if (v.role == Plan::tower) {
            v.wall = s.wall == 1 || s.wall == 2 ? s.wall : (r1 < A.parts.tower_stone ? 1 : 2);
            v.roof = r2 < A.parts.tower_slate || s.roof == 3 ? 1 : s.roof;  // slate, mostly; never thatch
        }
        // the parts that are mirror images of each other are made alike
        if (v.mirror >= 0 && v.mirror < static_cast<int>(k)) {
            v.wall = P.volumes[static_cast<std::size_t>(v.mirror)].wall;
            v.roof = P.volumes[static_cast<std::size_t>(v.mirror)].roof;
        }
    }
    // ---- how each front is dressed, by its wall and the seed: stone has quoins, lintels or arches over its windows and
    // a string course between its storeys; brick a soldier course or an arch, now and then a lintel and quoins of stone,
    // a string course; timber its frame's rails and a plinth of stone that stands out; boards heads of timber and the
    // plinth. Then the door's hood or canopy and steps, gutters and downpipes, and the caps of the ridges.
    FeatureRng dress(looks, salt("house_dress"));
    // (a house has string courses, plinths that stand out and sills, or has none: each by a draw of its own, so that an
    // architecture that always has them, as the classic one, leaves every other draw where it was)
    const auto has_dress = [&](int which, double chance) { return static_cast<double>(hash3(looks, which, 0xd7e55) >> 11) * 0x1.0p-53 < chance; };
    const bool coursed = has_dress(1, A.dress.courses), plinthed = has_dress(2, A.dress.plinths);
    P.sills = has_dress(3, A.dress.sills);
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        Vol& v = P.volumes[k];
        const double r1 = dress.uniform(), r2 = dress.uniform();
        const bool tower = v.role == Plan::tower;
        switch (v.wall) {
            case 0: v.head = Plan::no_head, v.plinth = !tower && plinthed; break;
            case 1:
                v.head = pick_of(A.weight.stone_head, r1) == 0 ? Plan::lintel : Plan::stone_arch;
                v.quoins = r2 < A.dress.quoins, v.course = v.storeys == 2 && coursed;
                break;
            case 2: {
                const int head = pick_of(A.weight.brick_head, r1);
                v.head = head == 0 ? Plan::soldiers : (head == 1 ? Plan::brick_arch : Plan::lintel);
                v.quoins = r2 < A.dress.brick_quoins, v.course = v.storeys == 2 && coursed;
                break;
            }
            default: v.head = Plan::timber_head, v.plinth = !tower && plinthed; break;
        }
        if (tower) v.head = Plan::no_head, v.course = false;  // (slits, under no head)
        if (v.mirror >= 0 && v.mirror < static_cast<int>(k)) {
            const Vol& o = P.volumes[static_cast<std::size_t>(v.mirror)];
            v.head = o.head, v.quoins = o.quoins, v.course = o.course, v.plinth = o.plinth;
        }
    }
    {
        const double r_hood = dress.uniform(), r_steps = dress.uniform(), r_wood = dress.uniform(), r_gutters = dress.uniform(), r_pipes = dress.uniform(),
                     r_cap = dress.uniform();
        const Vol& m = P.volumes[0];
        const int dv_wall = P.fronts.empty() ? m.wall : P.volumes[static_cast<std::size_t>(P.fronts[0].volume)].wall;
        const int over_door = pick_of(A.weight.door, r_hood);
        P.over_door = has(P.parts, kPorch) || over_door == 0 ? Plan::no_hood : (over_door == 1 || !K.canopy_fits ? Plan::hood : Plan::canopy);
        P.steps = r_steps < 0.4 ? 2 : 1;
        P.timber_steps = dv_wall == 3 || (dv_wall == 0 && r_wood < 0.5);
        // (thatch drips from its eaves, and has no gutter)
        P.gutters = m.roof != 3 && (m.top == Plan::gable_x || m.top == Plan::hip) && r_gutters < (m.roof == 0 ? 0.5 : 0.85);
        if (P.gutters) {
            // at the corners of the main block's front that show on its ground floor (both, or neither, on a house that
            // is its own mirror image)
            bool west = false, east = false;
            for (const Plan::Front& f : P.fronts)
                if (f.volume == 0 && (f.floors & 1)) west = west || std::fabs(f.x0 - m.x0) < 1e-9, east = east || std::fabs(f.x1 - m.x1) < 1e-9;
            if (P.symmetric) P.downpipes = west && east ? 3 : 0;
            else P.downpipes = (west && r_pipes < 0.7 ? 1 : 0) | (east && (r_pipes >= 0.35 || !west) ? 2 : 0);
        }
        P.cap = m.roof == 3 ? Plan::straw : (m.roof == 1 && r_cap < 0.5 ? Plan::lead : Plan::tiles);
    }
    const Projection V = standing_view(P.h);
    // ---- a second chimney on a large house that is not its own mirror image (a main block 5 metres wide, or 4 of two
    // storeys, or one with a wing behind): at the back of its wing behind, else toward the other end of the main ridge
    // from the first (never its mirror image, but where the house lets pairs stand); where it stays on the screen, its
    // shadow in the reach, and well apart from the first. An architecture of more chimneys: then a third, and so on up
    // to its most, each as often again, along the main ridge wherever one stands well apart from the others; and on a
    // house that is its own mirror image and lets pairs stand, two more, mirror images about its axis.
    {
        const double r_second = dress.uniform();
        const Vol& m = P.volumes[0];
        const bool large = m.x1 - m.x0 >= 5.0 - 1e-9 || (m.storeys == 2 && m.x1 - m.x0 >= 4.0 - 1e-9) || has(P.parts, kBehind);
        const int most = std::max(1, static_cast<int>(A.chimney.most));
        const auto stands = [&](const Plan::Chimney& t) {
            bool apart = true;  // (not one over the other on the screen)
            for (const Plan::Chimney& o : P.chimneys) apart = apart && std::fabs(t.x - o.x) >= kChimneysApart - 1e-9;
            const bool on_screen = V.row(V3{t.x, t.y - K.chimney_d / 2, t.top}) >= -0.5 && t.x - K.chimney_w / 2 >= 0 && t.x + K.chimney_w / 2 <= P.w;
            const bool in_reach = t.x + K.chimney_w / 2 - V.to_light().x * t.top <= P.w + kShadowRoom && V.row(V.shadow(V3{t.x, t.y + K.chimney_d / 2, t.top})) <= P.h + kShadowRoom + 1e-9;
            return apart && on_screen && in_reach;
        };
        if (P.symmetric && P.pairs && most >= 3 && large && r_second < A.chimney.second && P.chimneys.size() == 1 && m.top != Plan::gable_y) {
            Plan::Chimney c;
            c.volume = 0;
            c.foot = ridge_z(m) - 0.5, c.top = ridge_z(m) + K.chimney_up;
            c.y = (m.y0 + m.y1) / 2;
            double out = (m.x1 - m.x0) / 2 - K.chimney_end;  // (from the axis: toward the ends of the ridge)
            if (m.top == Plan::hip) out = std::min(out, std::max(0.0, (m.x1 - m.x0) / 2 - (m.y1 - m.y0) / 2 - 0.25));
            out = std::floor(out * 16 + 1e-9) / 16;
            Plan::Chimney west = c, east = c;
            west.x = P.axis - out, east.x = P.axis + out;
            if (out >= kChimneysApart - 1e-9 && stands(west) && stands(east)) {
                P.chimneys.push_back(west);
                P.chimneys.push_back(east);
            }
        }
        if (!P.symmetric && large && r_second < A.chimney.second && P.chimneys.size() == 1) {
            const Plan::Chimney first = P.chimneys[0];
            std::vector<Plan::Chimney> tries;
            for (std::size_t k = 0; k < P.volumes.size(); ++k) {
                const Vol& b = P.volumes[k];
                if (b.role != Plan::behind) continue;
                Plan::Chimney c;
                c.volume = static_cast<int>(k);
                c.x = (b.x0 + b.x1) / 2, c.y = b.y0 + 0.5;
                c.foot = ridge_z(b) - 0.5, c.top = ridge_z(b) + K.chimney_up;
                tries.push_back(c);
            }
            Plan::Chimney c;
            c.volume = 0;
            c.foot = ridge_z(m) - 0.5, c.top = ridge_z(m) + K.chimney_up;
            if (m.top == Plan::gable_y) {
                c.x = first.x, c.y = first.y < (m.y0 + m.y1) / 2 ? q8(m.y1 - 0.75) : q8(m.y0 + 0.75);
            } else {
                // (never the mirror image of the first about the middle of the block: two chimneys at its two ends would stand
                // as a pair; then half way from the middle to the end)
                const double mid = (m.x0 + m.x1) / 2;
                double x = first.x <= mid ? m.x1 - K.chimney_end : m.x0 + K.chimney_end;
                if (!P.pairs && std::fabs((x - mid) + (first.x - mid)) < 0.125) x = mid + (x - mid) / 2;
                if (m.top == Plan::hip) {
                    const double half = std::max(0.0, (m.x1 - m.x0) / 2 - (m.y1 - m.y0) / 2);
                    x = std::clamp(x, mid - std::max(0.0, half - 0.25), mid + std::max(0.0, half - 0.25));
                }
                c.x = std::round(x * 16) / 16, c.y = (m.y0 + m.y1) / 2;
            }
            tries.push_back(c);
            if (most > 2 && m.top != Plan::gable_y)
                for (const double along : {0.5, 0.25, 0.75, 0.125, 0.875, 0.375, 0.625}) {
                    // (an architecture of many chimneys: more places along the main ridge)
                    const double mid = (m.x0 + m.x1) / 2;
                    double x = std::clamp(m.x0 + (m.x1 - m.x0) * along, m.x0 + K.chimney_end, m.x1 - K.chimney_end);
                    if (m.top == Plan::hip) {
                        const double half = std::max(0.0, (m.x1 - m.x0) / 2 - (m.y1 - m.y0) / 2);
                        x = std::clamp(x, mid - std::max(0.0, half - 0.25), mid + std::max(0.0, half - 0.25));
                    }
                    c.x = std::round(x * 16) / 16;
                    tries.push_back(c);
                }
            for (int count = 2; count <= most; ++count) {
                // (each one after the second as often again, by a draw of its own)
                if (count > 2 && !(own_draw(8 + count) < A.chimney.second)) break;
                bool placed = false;
                for (const Plan::Chimney& t : tries)
                    if (stands(t)) {
                        P.chimneys.push_back(t);
                        placed = true;
                        break;
                    }
                if (!placed) break;
            }
        }
    }
    // ---- the places of each front, and which have windows, by a rule that keeps a row its own mirror image
    for (std::size_t k = 0; k < P.fronts.size(); ++k) {
        Plan::Front& fr = P.fronts[k];
        const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
        FeatureRng r(looks, salt("house_front") + k);
        fr.rule = r.chance(0.5) ? 90 : 150;
        const int steps1 = 1 + r.below(4), steps2 = 2 + r.below(4);
        const uint64_t bits1 = r.next(), bits2 = r.next(), lamp_bits = r.next();
        fr.shutters = v.wall != 1 && r.chance(A.dress.shutters);
        fr.boxes = r.chance(A.dress.boxes);
        if (!K.shutters_fit) fr.shutters = false;  // (windows too close for shutters between them)
        const bool gable_lit = r.chance(0.5);
        // (the first front of its volume: the one that holds a window in its gable, if it has one)
        bool first = true;
        for (std::size_t j = 0; j < k; ++j) first = first && P.fronts[j].volume != fr.volume;
        if (fr.mirror >= 0 && fr.mirror < static_cast<int>(k)) {
            // the mirror image of its partner (each row being its own mirror image, the same rows)
            const Plan::Front& o = P.fronts[static_cast<std::size_t>(fr.mirror)];
            fr.rule = o.rule, fr.shutters = o.shutters, fr.boxes = o.boxes;
            fr.axis = P.w - o.axis;
            fr.slot.clear();
            for (auto it = o.slot.rbegin(); it != o.slot.rend(); ++it) fr.slot.push_back(P.w - *it);
            fr.low.assign(o.low.rbegin(), o.low.rend());
            fr.high.assign(o.high.rbegin(), o.high.rend());
            fr.lit_low.assign(o.lit_low.rbegin(), o.lit_low.rend());
            fr.lit_high.assign(o.lit_high.rbegin(), o.lit_high.rend());
            fr.gable = o.gable && first, fr.gable_lit = o.gable_lit && first;
            continue;
        }
        if (v.role == Plan::tower) {
            // a tower: a slit on its axis for each storey it has above the ground
            fr.axis = (v.x0 + v.x1) / 2;
            fr.slot.assign(1, fr.axis);
            fr.low = {1};
            fr.high = {static_cast<uint8_t>(v.zw >= K.two + 0.25 ? 1 : 0)};
            fr.lit_low = {static_cast<uint8_t>(lamp_bits & 1)};
            fr.lit_high = {static_cast<uint8_t>((lamp_bits >> 1) & 1)};
            fr.shutters = fr.boxes = false;
            continue;
        }
        // places a bay apart about the axis (a metre, in the classic architecture), each with the wall it needs clear
        // either side of it inside the span (half a metre) (an odd number about a door, the door in the middle one, and
        // over it)
        const double room = std::min(fr.axis - fr.x0, fr.x1 - fr.axis);
        const bool about_door = fr.door || (fr.volume == P.fronts[0].volume && std::fabs(fr.axis - P.door) < 1e-9);
        const double bays = (room - K.clear) / K.bay;  // (how many bays out from the axis a place may be)
        int n = 0;
        if (about_door) n = 2 * static_cast<int>(std::floor(bays + 1e-9)) + 1;
        else {
            const int odd = 2 * static_cast<int>(std::floor(bays + 1e-9)) + 1, even = 2 * static_cast<int>(std::floor(bays + 0.5 + 1e-9));
            n = std::max(odd, even);
        }
        n = std::max(n, 0);
        // (about a door that is set to one side: as many places as each side of it has room for, so that the row fills
        // its wall and is not its own mirror image)
        int west = -1;
        if (about_door && P.aside && n > 0) {
            west = std::max(0, static_cast<int>(std::floor((fr.axis - fr.x0 - K.clear) / K.bay + 1e-9)));
            n = west + 1 + std::max(0, static_cast<int>(std::floor((fr.x1 - fr.axis - K.clear) / K.bay + 1e-9)));
        }
        fr.slot.clear();
        for (int i = 0; i < n; ++i) fr.slot.push_back(west >= 0 ? fr.axis + (i - west) * K.bay : fr.axis + (i - (n - 1) / 2.0) * K.bay);
        const int mid = about_door ? (west >= 0 ? west : n / 2) : -1;
        std::vector<uint8_t> row = symmetric_row(n, fr.rule, steps1, bits1);
        std::vector<uint8_t> row2 = symmetric_row(n, fr.rule, steps2, bits2);
        // (an architecture whose fronts are full of windows fills the places the rule leaves blank, as often as it says, a
        // place and its mirror image together: never, in the classic one)
        if (A.house.full > 0)
            for (int i = 0; i < n; ++i) {
                const int from_end = std::min(i, n - 1 - i);
                const auto filled = [&](uint64_t bits) { return static_cast<double>(hash3(bits, from_end, 0xf011) >> 11) * 0x1.0p-53 < A.house.full; };
                if (filled(bits1)) row[static_cast<std::size_t>(i)] = 1;
                if (filled(bits2)) row2[static_cast<std::size_t>(i)] = 1;
            }
        int windows = 0;
        for (int i = 0; i < n; ++i) windows += (fr.door ? i != mid : true) && row[static_cast<std::size_t>(i)];
        if (windows == 0) std::fill(row.begin(), row.end(), 1);
        const std::vector<uint8_t> lamps = symmetric_row(n, 150, 2, lamp_bits);
        const bool porch_here = about_door && has(P.parts, kPorch);
        fr.low.assign(static_cast<std::size_t>(n), 0);
        fr.high.assign(static_cast<std::size_t>(n), 0);
        fr.lit_low.assign(static_cast<std::size_t>(n), 0);
        fr.lit_high.assign(static_cast<std::size_t>(n), 0);
        for (int i = 0; i < n; ++i) {
            const std::size_t u = static_cast<std::size_t>(i);
            fr.low[u] = (fr.floors & 1) && !(fr.door && i == mid) && row[u];
            fr.high[u] = (fr.floors & 2) && v.storeys == 2 && (row2[u] || i == mid) && !(porch_here && i == mid);
            fr.lit_low[u] = fr.low[u] && (lamps[u] || i % 2 == 1);
            fr.lit_high[u] = fr.high[u] && !lamps[u];
        }
        // a window in a gable that faces the south, where it shows tall enough under the barge boards and nothing stands
        // before it (a wing, a tower, a porch, whose roofs would hide it): in the middle of the gable, on its volume's first
        // front
        if (v.top == Plan::gable_y && first) {
            const double shows = V.rows_up(v.pitch * (v.x1 - v.x0) / 2) - south_rows(V, v.pitch) * v.over, mid = (v.x0 + v.x1) / 2;
            bool hidden = false;
            for (const Vol& o : P.volumes)
                hidden = hidden || ((o.role == Plan::wing || o.role == Plan::tower || o.role == Plan::porch) && o.y1 > v.y1 + 1e-9 && o.x0 - K.over < mid + 0.25 &&
                                    mid - 0.25 < o.x1 + K.over);
            fr.gable = shows >= 0.25 + 0.375 + 0.125 && !hidden;
            fr.gable_lit = fr.gable && gable_lit;
        }
    }
    // ---- dormers on the south slope of the main roof where it is large (not of thatch), by the seed: in a row about the
    // axis of the main front (of the house, on one that is its own mirror image), K.dormer_gap apart, one on the axis, or
    // three, four or five (as many as its architecture has in a row at the most); never a pair alone, but where the
    // house lets pairs stand. Each stands kDormerBack behind the main front, its front K.dormer_h above
    // the slope, its ridge kDormerUnder under the main ridge, within the slope (inside its hips) and clear of the roofs of
    // the wings and towers that run into it.
    {
        const double r_have = dress.uniform(), r_count = dress.uniform();
        const uint64_t lamp_bits = dress.next();
        const Vol& m = P.volumes[0];
        if ((m.top == Plan::gable_x || m.top == Plan::hip) && m.roof != 3 && r_have < A.dormer.often) {
            const double ze = eaves_z(m), Y1 = m.y1 + K.over, foot = ze + m.pitch * (K.over + kDormerBack), zw = foot + K.dormer_h;
            const double ridge = zw + K.thick + m.pitch * K.dormer_w / 2;
            const double axis = P.symmetric ? P.axis : (!P.fronts.empty() && P.fronts[0].volume == 0 ? P.fronts[0].axis : down8((m.x0 + m.x1) / 2));
            // (the run up the slope to its ridge: inside a hip by as much)
            const double up = (ridge - ze) / m.pitch;
            const auto fits = [&](double x) {
                const double x0 = x - K.dormer_w / 2, x1 = x + K.dormer_w / 2;
                double lo = m.x0 + 0.25, hi = m.x1 - 0.25;
                if (m.top == Plan::hip) lo = std::max(lo, m.x0 - K.over + up + 0.125), hi = std::min(hi, m.x1 + K.over - up - 0.125);
                if (x0 - K.over < lo - 1e-9 || x1 + K.over > hi + 1e-9) return false;
                for (const Vol& o : P.volumes)
                    if ((o.role == Plan::wing || o.role == Plan::tower) && o.x0 - K.over - 0.25 < x1 + K.over && x0 - K.over < o.x1 + K.over + 0.25) return false;
                return true;
            };
            std::vector<std::vector<double>> sets;  // the rows that fit, in steps of K.dormer_gap from the axis
            std::vector<std::vector<double>> rows;  // (of one, of three, of four ... : {0}, {-1, 0, 1}, {-1.5, -0.5, 0.5, 1.5} ...)
            for (int count = 1; count <= std::max(1, static_cast<int>(A.dormer.most)); ++count) {
                if (count == 2 && !P.pairs) continue;
                std::vector<double> ks;
                for (int i = 0; i < count; ++i) ks.push_back(i - (count - 1) / 2.0);
                rows.push_back(ks);
            }
            for (const std::vector<double>& ks : rows) {
                bool all = ridge <= ridge_z(m) - kDormerUnder + 1e-9;
                std::vector<double> xs;
                for (const double k : ks) {
                    const double x = axis + k * K.dormer_gap;
                    all = all && fits(x);
                    xs.push_back(x);
                }
                if (all) sets.push_back(xs);
            }
            if (!sets.empty()) {
                const std::vector<double>& xs = sets[std::min(sets.size() - 1, static_cast<std::size_t>(r_count * static_cast<double>(sets.size())))];
                const int n = static_cast<int>(xs.size());
                const std::vector<uint8_t> lamps = symmetric_row(n, 150, 2, lamp_bits);
                for (int i = 0; i < n; ++i) {
                    Plan::Dormer d;
                    d.volume = 0;
                    d.x0 = xs[static_cast<std::size_t>(i)] - K.dormer_w / 2, d.x1 = xs[static_cast<std::size_t>(i)] + K.dormer_w / 2;
                    d.y1 = m.y1 - kDormerBack;
                    d.y0 = Y1 - (ridge - ze) / m.pitch - 0.25;  // (where its ridge runs into the slope, and a little more)
                    d.foot = foot, d.zw = zw;
                    d.lit = !lamps[static_cast<std::size_t>(i)];
                    d.mirror = P.symmetric ? n - 1 - i : -1;
                    P.dormers.push_back(d);
                }
            }
        }
    }
    // ---- at dusk: in no row of windows (at one height on the screen) are two lit alone that are mirror images about the
    // door or about the middle of their front (a row of dormers: their axis), as a pair of eyes would be: there a third is
    // lit, or else one put out (but on a house that lets pairs stand)
    if (!P.pairs) {
        struct Win {
            uint8_t* flag = nullptr;  // (a window of a front)
            bool* on = nullptr;       // (a gable's, a dormer's)
            int group = 0;            // its front (-1: the dormers)
            double x = 0, axis = 0;   // its middle; the axis of its front or its row
            bool lit() const { return flag ? *flag != 0 : *on; }
            void light(bool v) const {
                if (flag) *flag = v;
                else *on = v;
            }
        };
        std::map<std::pair<long, int>, std::vector<Win>> rows;
        for (std::size_t k = 0; k < P.fronts.size(); ++k) {
            Plan::Front& fr = P.fronts[k];
            const long foot = std::lround(V.row(V3{0, P.volumes[static_cast<std::size_t>(fr.volume)].y1, 0}) * 64);
            const bool tower = P.volumes[static_cast<std::size_t>(fr.volume)].role == Plan::tower;
            const int g = static_cast<int>(k);
            for (std::size_t i = 0; i < fr.slot.size(); ++i) {
                if (fr.low[i]) rows[{foot, tower ? 3 : 0}].push_back({&fr.lit_low[i], nullptr, g, fr.slot[i], fr.axis});
                if (fr.high[i]) rows[{foot, tower ? 4 : 1}].push_back({&fr.lit_high[i], nullptr, g, fr.slot[i], fr.axis});
            }
            const Vol& gv = P.volumes[static_cast<std::size_t>(fr.volume)];
            if (fr.gable) rows[{foot, 2}].push_back({nullptr, &fr.gable_lit, g, (gv.x0 + gv.x1) / 2, fr.axis});
        }
        for (Plan::Dormer& d : P.dormers) {
            const double axis = (P.dormers.front().x0 + P.dormers.back().x1) / 2;
            rows[{std::lround(V.row(V3{0, d.y1, d.foot}) * 64), 5}].push_back({nullptr, &d.lit, -1, (d.x0 + d.x1) / 2, axis});
        }
        for (auto& [key, row] : rows) {
            std::vector<const Win*> lit;
            for (const Win& w : row)
                if (w.lit()) lit.push_back(&w);
            if (lit.size() != 2) continue;
            const double sum = lit[0]->x + lit[1]->x;
            const bool pair = std::fabs(sum - 2 * P.door) < 1e-9 || (lit[0]->group == lit[1]->group && std::fabs(sum - 2 * lit[0]->axis) < 1e-9);
            if (!pair) continue;
            // the unlit window of the row nearest the middle of the pair, else the pair less the one to the east
            const Win* third = nullptr;
            for (const Win& w : row)
                if (!w.lit() && (!third || std::fabs(w.x - sum / 2) < std::fabs(third->x - sum / 2))) third = &w;
            if (third) third->light(true);
            else (lit[0]->x > lit[1]->x ? lit[0] : lit[1])->light(false);
        }
    }
    return P;
}

namespace {

// ============================================================ drawing ==

// The world a house is drawn in.
struct World {
    const Scale& S;
    const Building& b;
    const Plan& P;
    Projection V;  // the view, in pixels
    int weather = 0;
    bool dusk = false, snowy = false;
    TorusLayout L;
    Grid masses, fallen, swept, swept2, drifts, clumps;
    World(const Scale& s, const Building& bb, const Plan& p, const Tint& tint, int w)
        : S(s), b(bb), P(p), V(standing_view(p.h * s.T)), weather(w), L(patches_of(bb)) {
        const Biome& biome = biome_of(tint);
        dusk = biome.lamps;
        snowy = biome.snow;
        masses = L.blobs(1, life_rule("B4678/S35678"), 0.42, 30);
        fallen = weather >= 2 ? L.blobs(2, life_rule("B4678/S35678"), 0.40, 30) : Grid(1, 1);
        clumps = weather >= 1 ? L.blobs(3, life_rule("B4678/S35678"), weather >= 2 ? 0.46 : 0.42, 30) : Grid(1, 1);
        swept = snowy ? L.blobs(5, life_rule("B4678/S35678"), 0.42, 30) : Grid(1, 1);
        swept2 = snowy ? L.blobs(6, life_rule("B4678/S35678"), 0.42, 30) : Grid(1, 1);
        drifts = snowy ? L.blobs(7, life_rule("B4678/S35678"), 0.45, 30) : Grid(1, 1);
    }
    bool at(const Grid& g, int x, int y) const { return patch_at(S, g, x, y) != 0; }
};

// ------------------------------------------------------------- roofing --

// The ramps of a roofing.
uint8_t roof_main(int roof) { return roof == 0 ? kShake : (roof == 1 ? kSlate : (roof == 2 ? kClay : kThatch)); }
uint8_t roof_dark(int roof) { return roof == 0 ? kShakeDark : (roof == 1 ? kSlateDark : (roof == 2 ? kClayDark : kThatchDark)); }

// The tone of a pixel of roofing from where it lies on its slope: v how far up from the eaves, across the courses,
// in pixels of the screen; u along them. Courses run along the eaves, `ch` pixels apart. In each the butt, toward the
// eaves, catches the light, and the course above throws a shadow on its top (two rows of it where a course is high
// enough).
struct Roofing {
    int roof = 0;
    uint64_t seed = 0;
    int ch = 7, sw = 9;  // course height (on a slope that faces the south), shingle width
    int dash = 5;        // thatch: the rows of a dash of straw
    const int* across = nullptr;  // pantiles: the tones across a tile, sw of them
    Grid patch;          // shingles of another age, in patches: a majority rule over the shingles
    Roofing(const Scale& S, int roof_, uint64_t seed_) : roof(roof_), seed(seed_) {
        ch = S.px(roof == 0 ? 7 : (roof == 1 ? 6 : (roof == 2 ? 8 : 9)));
        sw = S.px(roof == 0 ? 9 : (roof == 1 ? 10 : 8));
        dash = S.px(5);
        static const int k8[8] = {4, 5, 6, 7, 6, 5, 4, 3}, k6[6] = {4, 5, 7, 6, 5, 3}, k4[4] = {4, 6, 5, 3};
        across = sw >= 8 ? k8 : (sw >= 6 ? k6 : k4);
        patch = life_like(random_grid(64, 64, 0.42, FeatureRng(seed, salt("roof_patches"))), life_rule("B5678/S45678"), 6);
    }
    struct Spot {
        int course, shingle, rr, rows, lu;
    };
    // where (u, v) lies, on a slope whose courses are c pixels apart on the screen
    Spot where(int surf, double u, double v, double c) const {
        const int course = static_cast<int>(std::floor(v / c));
        const double in = v - course * c;                                    // up from the butt of its course
        const int rows = std::max(1, static_cast<int>(std::lround(c)));
        const int rr = std::clamp(static_cast<int>(std::ceil(c - in)) - 1, 0, rows - 1);  // 0 just under the course above
        const int iu = static_cast<int>(std::floor(u));
        const int off = static_cast<int>(hash3(seed, course, surf) % static_cast<uint64_t>(sw)) + (course % 2) * (sw / 2);
        const int uu = iu + off;
        const int shingle = floor_div(uu, sw);
        return {course, shingle, rr, rows, uu - shingle * sw};
    }
    int tone(int surf, double u, double v, double c) const {
        const Spot s = where(surf, u, v, c);
        const uint64_t r = hash3(seed, s.course * 1000 + surf, s.shingle);
        const int older = patch.get(s.shingle + 23 * surf, s.course) ? -1 : 0;
        const int shift = ((r & 7) == 0 ? -1 : ((r & 7) == 1 ? 1 : 0)) + older;
        const bool soft = s.rows >= 5;
        if (roof == 3) {
            // thatch: straws down the slope in dashes, staggered from one column to the next, and soft lines where
            // the courses are tied
            const int iu = static_cast<int>(std::floor(u)), iv = static_cast<int>(std::floor(v));
            const int stagger = static_cast<int>(hash3(seed, iu, 7 + surf) % static_cast<uint64_t>(dash));
            const uint64_t q = hash3(seed, iu, floor_div(iv + stagger, dash) + surf * 100);
            if (s.rr == 0) return (q & 1) ? 3 : 4;
            return ((q & 3) == 0 ? 4 : ((q & 3) == 1 ? 6 : 5)) + older;
        }
        if (roof == 2) {
            int t = across[s.lu] + older;
            if (s.rr == 0) t = std::min(t, 2);
            else if (s.rr == 1 && soft) t -= 1;
            else if (s.rr == s.rows - 1) t += 1;
            return t;
        }
        if (s.rr == 0) return 2;
        if (s.rr == 1 && soft) return 3;
        if (s.lu == 0) return 2;
        if (s.lu == 1) return 6 + std::min(0, shift);
        if (s.rr == s.rows - 1) return 6 + shift;
        int t = 5 + shift;
        if (roof == 0 && s.lu >= 2 && (hash3(seed, static_cast<int64_t>(std::floor(u)), s.course) % 7) == 0) t -= 1;  // the grain of the shakes
        return t;
    }
    // A shingle that has come away, on an old roof: the batten shows in the dark under it.
    bool missing(int surf, double u, double v, double c) const {
        if (roof >= 2) return false;
        const Spot s = where(surf, u, v, c);
        return hash3(seed ^ 0x5151, s.course * 1000 + surf, s.shingle) % 61 == 0 && s.rr >= 1 && s.rr < s.rows - 1;
    }
};

// The fewest columns a course on a slope that faces east or west may have (on tiles of 16: four).
double least_columns(const Scale& S) { return S.pick(4.0, 3.0, 3.0); }

// The skin of a volume's roof. Each slope lays its courses along its own eaves: on one that faces the south a course
// is a row of the screen, on one that faces east or west a column, and they meet in the hips at one height (the run
// across the ground between two courses is the same on every slope of a roof).
struct RoofSkin {
    const World* w = nullptr;
    const Vol* v = nullptr;
    int index = 0;
    const Roofing* roofing = nullptr;
    double pitch = 0;  // (its volume's)
    // the geometry in pixels, for the boards at its edges
    double X0 = 0, X1 = 0, Y0 = 0, Y1 = 0, ze = 0, thick = 3, over = 4, xc = 0;
    Paint operator()(const Surf& f) const;
};

Paint RoofSkin::operator()(const Surf& f) const {
    const Scale& S = w->S;
    const Projection& V = w->V;
    const int roof = v->roof;
    const uint8_t r_main = roof_main(roof), r_dark = roof_dark(roof);
    const int x = f.sx, y = f.sy;
    if (f.face == Face::south || f.face == Face::top) {
        // the boards at the edge of the eaves, the barge boards of a gable that faces the south: lit along their top
        double outer = ze;  // the outer surface over this point
        if (v->top == Plan::gable_y) outer = ze + pitch * std::min(f.p.x - X0, X1 - f.p.x);
        else if (v->top == Plan::lean_e) outer = ze + pitch * (X1 - f.p.x);
        else if (v->top == Plan::lean_w) outer = ze + pitch * (f.p.x - X0);
        const double down = V.rows_up(outer - f.p.z), deep = V.rows_up(thick);  // rows down from the top of the boards; their rows
        const uint8_t board = roof == 3 ? r_dark : static_cast<uint8_t>(kBeam);
        if (w->snowy && down < 1.0) return Paint{kSnow, 7};
        if (roof == 3 && v->top != Plan::gable_y) return Paint{r_main, down < 1.0 ? 5 : (down < 2.0 ? 3 : 2)};  // thatch ends in a thick, rounded edge
        const bool barge = v->top == Plan::gable_y && f.p.x > X0 + 0.5 && f.p.x < X1 - 0.5;
        const bool west = f.p.x < xc;
        if (barge) return Paint{board, down < 1.0 ? (west ? 6 : 5) : (down >= deep - 1.0 ? 2 : (west ? 5 : 3))};
        return Paint{down < 1.0 ? r_main : r_dark, down < 1.0 ? 6 : (down < 2.0 ? 2 : 1)};
    }
    // which slope, and where on it, in pixels of the screen across its courses
    const int slope = f.slope;
    const double run_rows = slope == 0 ? south_rows(V, pitch) : (slope == 3 ? north_rows(V, pitch) : 1.0);
    double course = slope == 3 ? roofing->ch : roofing->ch / south_rows(V, pitch) * run_rows;
    // (on a slope that faces east or west a course is a column, as narrow as a course is high on one that faces the south,
    // less the view's half: on tiles of 16 two or three columns, which read as stripes. There every other course of the
    // south slope's is laid, so that a course is four columns or more; those that are laid still meet in the hips.)
    if ((slope == 1 || slope == 2) && course < least_columns(S)) course *= std::ceil(least_columns(S) / course - 1e-9);
    double v_screen = f.v * run_rows;
    double u = f.u;
    int light = slope == 0 ? 0 : (slope == 1 ? -1 : 1);
    if (f.face == Face::side) {
        // the cone of a round tower: courses are level rings, the front halves of circles on the screen
        // (up its front, a step up the cone goes back 1 / pitch of it)
        const double rows = V.rows_up(1.0) + V.rows_back(1.0 / pitch);
        v_screen = std::max(0.0, f.v - thick) * rows;
        u = f.u;
        light = f.band >= 7 ? 1 : (f.band >= 5 ? 0 : -1);
        const bool ring_top = V.rows_up(f.v) > V.rows_up(thick) - 1;
        if (f.v < thick) return Paint{ring_top ? r_main : r_dark, ring_top ? 6 + light : 2};  // the ring of its eaves
    }
    const int surf = index * 8 + slope;
    // snow on a roof in a hard winter, but for patches that the wind has swept bare; the courses show through it faintly
    if (w->snowy && !(w->at(w->swept, x, y) && w->at(w->swept2, x, y))) {
        const Roofing::Spot sp = roofing->where(surf, u, v_screen, course);
        int tone = 6 + std::max(light, -1) - (w->at(w->drifts, x, y) ? 1 : 0);
        if (sp.rr == 0) tone -= 1;
        if (hash3(w->b.seed ^ 0x77, x, y) % 41 == 0) tone = 8;  // a glint
        return Paint{light < 0 ? kSnowShade : kSnow, tone};
    }
    // moss where the damp stays: low on the slopes, near the eaves, and on the slopes in shade, which the sun does not
    // dry; on an old roof the clumps are larger and reach further up
    if (w->weather >= 1) {
        const int reach = S.px(w->weather >= 2 ? 44 : 28);
        const auto damp = [&](int xx, int yy) {
            if (!w->at(w->clumps, xx, yy)) return false;
            if (slope == 0) return v_screen < reach;
            if (slope == 2) return v_screen < reach / 2;  // in the sun: only by the eaves
            return true;                                  // in shade
        };
        if (damp(x, y)) {
            const bool lit = !damp(x, y - 1) || !damp(x - 1, y), dark = !damp(x, y + 1) || !damp(x + 1, y);
            return Paint{kMoss, lit && !dark ? 6 : (dark && !lit ? 3 : (hash3(w->b.seed, x, y) % 5 == 0 ? 4 : 5))};
        }
    }
    if (w->weather >= 2 && roofing->missing(surf, u, v_screen, course)) {
        const Roofing::Spot sp = roofing->where(surf, u, v_screen, course);
        return Paint{r_dark, sp.rr == sp.rows / 2 ? 4 : 2};
    }
    return Paint{r_main, roofing->tone(surf, u, v_screen, course) + light};
}

// ------------------------------------------------------------- fronts --

struct Opening {
    int cx;           // its middle
    int top, bottom;  // rows [top, bottom)
    int half;         // half the width of its frame
    bool door = false, shutters = false, box = false, lit = false, slit = false;
};

void timber_member(Flat& p, int x0, int y0, int x1, int y1, bool upright) {
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            int tone = 4;
            if (upright) tone = x == x0 ? 5 : (x == x1 - 1 ? 2 : 4);
            else tone = y == y0 ? 5 : (y == y1 - 1 ? 2 : 4);
            p.put(x, y, kBeam, tone);
        }
}

// The ramp of a wall's own stuff, where its thickness shows in the reveal of an opening.
uint8_t wall_stuff(int wall) { return wall == 1 ? kStone : (wall == 2 ? kBrick : (wall == 3 ? kBoard : kPlaster)); }

// The reveal of an opening, a window or a door set into the wall: the wall's thickness shows along the top of the hole
// and down its west side, in shade (the faces of the reveal that look down and to the east, away from the light), and
// the frame stands back in the rest of it. (Rows at its top and columns at its west side: two and two on tiles of 32,
// two and one on 24, one and one on 16.)
int reveal_top(const Scale& S) { return S.pick(1, 2, 2); }
int reveal_west(const Scale& S) { return S.pick(1, 1, 2); }
void reveal(const Scale& S, Flat& p, int x0, int x1, int top, int bottom, uint8_t stuff) {
    const int rt = reveal_top(S), rw = reveal_west(S);
    for (int y = top; y < bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            if (y < top + rt) p.put(x, y, stuff, y == top ? 1 : 2);
            else if (x < x0 + rw) p.put(x, y, stuff, x == x0 ? 2 : 3);
        }
}

// (Tiles of 32: a frame of two rings of a pixel, shutters of two boards with battens, a box of flowers three rows high.
// Smaller tiles: a frame of one ring on tiles of 16, shutters of one board; the rest in proportion. The sill is a solid
// of its own, that stands out under the hole: see dress_of.) The hole is [cx - half, cx + half) by
// [top, bottom); a window set into a wall shows its reveal along the top and the west side of it, the frame in the rest.
void window(const Scale& S, Flat& p, const Opening& o, int wall, int paint_choice, uint64_t id) {
    int x0 = o.cx - o.half, top = o.top;
    const int x1 = o.cx + o.half;  // the frame: [x0, x1) by [top, bottom)
    const uint8_t frame = wall == 1 ? kStonePale : kBeam;
    const uint8_t paint = static_cast<uint8_t>(kGreen + paint_choice);
    const int fw = S.small() || o.slit ? 1 : 2;  // the frame's rings
    const int head = S.px(2);                    // rows of glass in the shade of the head
    if (o.shutters) {
        const int sw = S.pick(4, 5, 7), batten = S.px(3);
        for (int side = 0; side < 2; ++side) {
            const int a = side == 0 ? x0 - sw : x1;
            for (int y = o.top; y < o.bottom; ++y)
                for (int x = a; x < a + sw; ++x) {
                    const int u = x - a, v = y - o.top, span = o.bottom - o.top;
                    int tone = u == 0 ? 6 : (u == sw - 1 || (sw >= 6 && u == sw / 2) ? 3 : 5);
                    if (y == o.top) tone = 6;
                    if (y == o.bottom - 1) tone = 3;
                    if (u > 0 && u < sw - 1 && (v == batten || v == span - 1 - batten)) tone = 6;  // the battens
                    p.put(x, y, paint, tone);
                }
        }
    }
    if (!o.slit) {
        reveal(S, p, x0, x1, o.top, o.bottom, wall_stuff(wall));
        x0 += reveal_west(S), top += reveal_top(S);
    }
    for (int y = top; y < o.bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            if (x == x0 || x == x1 - 1 || y == top || y == o.bottom - 1) {
                p.put(x, y, frame, (x == x0 || y == top) ? 6 : 3);
                continue;
            }
            if (fw == 2 && (x == x0 + 1 || x == x1 - 2 || y == top + 1 || y == o.bottom - 2)) {
                p.put(x, y, frame, (x == x0 + 1 || y == top + 1) ? 5 : 4);
                continue;
            }
            const int gx = x - (x0 + fw), gy = y - (top + fw), gw = x1 - x0 - 2 * fw, gh = o.bottom - top - 2 * fw;
            // the bars, where the glass is wide (high) enough for them: a small window (a dormer's) is one pane, never two
            // dark squares side by side; a window much wider than it is high has more lights across, so that it does not
            // become a pair of dark squares either, and a tall one more rows of panes (the windows of the classic
            // architecture: two by two)
            const int lights = gw >= 5 ? std::clamp(static_cast<int>(std::lround(gw / (0.75 * gh))), 2, (gw + 1) / 3) : 1;
            const int rows = gh >= 5 ? std::clamp(static_cast<int>(std::lround(gh * lights / (1.75 * gw))), 2, (gh + 1) / 3) : 1;
            bool bar = false;
            for (int k = 1; k < lights; ++k) bar = bar || gx == k * gw / lights;
            for (int k = 1; k < rows; ++k) bar = bar || gy == k * gh / rows;
            if (!o.slit && bar) {
                p.put(x, y, frame, o.lit ? 3 : 6);
                continue;
            }
            if (o.lit) {
                // lit from within: brightest in the lower panes, where the lamp is
                p.put(x, y, kLamp, gy < head ? 5 : (gy < gh / 2 ? 6 : 7));
                continue;
            }
            int tone = 2;
            if (gy < head) tone = 1;                                // in the shade of the head
            else if (gx < std::max(1, gw / 2) && gy < gh / 2) tone = 3;  // the upper left pane catches the sky
            if (gx > 0 && gx < gw / 2 && gy >= head && gy < gh / 2 && (gx + gy) % 7 == 3) tone = 6;  // a streak of light
            if (!o.slit && (id & 3) == 0 && gx >= gw / 2 + 1 && gy >= head && gx - gw / 2 - 1 < (gh - gy) / 3) tone = 0;  // a curtain
            p.put(x, y, kGlass, tone);
        }
    if (o.slit) {
        for (int x = x0 - 1; x < x1 + 1; ++x) p.put(x, o.bottom, frame, 6);  // (a slit's sill, in the wall)
    }
    if (o.box) {
        const int bh = S.px(3);  // the box's rows
        for (int x = o.cx - o.half; x < x1; ++x) {
            for (int k = 0; k < bh; ++k) p.put(x, o.bottom - bh + k, paint, k == 0 ? 5 : (k == bh - 1 ? 3 : 4));
            const uint64_t r = hash3(id, x, 1);
            const int high = S.px(2) + static_cast<int>(r % static_cast<uint64_t>(S.px(3)));
            for (int k = 1; k <= high; ++k) p.put(x, o.bottom - bh - k, kLeaf, k == high ? 6 : (k == 1 ? 3 : 4 + static_cast<int>((r >> 4) & 1)));
            if ((r >> 8) % 3 == 0) p.put(x, o.bottom - bh - high, kBloom, (r >> 12) & 1 ? 7 : 5);
        }
    }
}

// What is over a window in the wall above its hole, in the wall's stuff: a lintel of stone (one long stone), an arch of
// stone (voussoirs about a keystone) or of brick (bricks on end, rising to the middle), a soldier course of brick (bricks
// on end over the hole), a head of timber (a beam with its drip). (Tiles of 32: five rows over the hole and three past it
// on either side, an arch rising two more to its middle; on 16, three rows and two past, an arch one more.)
void head(const Scale& S, Flat& p, const Opening& o, Plan::Head kind, uint64_t id) {
    if (kind == Plan::no_head || o.slit || o.door) return;
    const int x0 = o.cx - o.half, x1 = o.cx + o.half, out = S.pick(2, 2, 3), rows = S.pick(3, 4, 5);
    const int a0 = x0 - out, a1 = x1 + out, w = a1 - a0, mid2 = a0 + a1;  // (twice the middle)
    if (kind == Plan::timber_head) {
        const int hr = S.pick(2, 3, 3);
        for (int y = o.top - hr; y < o.top; ++y)
            for (int x = x0 - out / 2; x < x1 + out / 2; ++x) p.put(x, y, kBeam, y == o.top - hr ? 6 : (y == o.top - 1 ? 2 : 4));
        return;
    }
    if (kind == Plan::lintel) {
        for (int y = o.top - rows; y < o.top; ++y)
            for (int x = a0; x < a1; ++x) {
                if (x == a0 || x == a1 - 1) {
                    p.put(x, y, kJoint, 3);
                    continue;
                }
                int tone = y == o.top - rows ? 7 : (y == o.top - 1 ? 4 : 6);
                if (x == a0 + 1) tone += 1;
                if (!S.small() && y > o.top - rows && y < o.top - 1 && hash3(id, x, y) % 9 == 0) tone -= 1;  // its tooling
                p.put(x, y, kStonePale, tone);
            }
        return;
    }
    if (kind == Plan::soldiers) {
        const int bw = S.pick(2, 2, 3);  // a brick on end, and its joint
        for (int y = o.top - rows; y < o.top; ++y)
            for (int x = a0; x < a1; ++x) {
                const int lu = floor_mod(x * 2 - mid2 + bw * 64, 2 * bw) / 2;  // (laid from the middle, a brick on it)
                if (lu == bw - 1 || y == o.top - rows) {
                    p.put(x, y, kMortar, y == o.top - rows ? 6 : 4);
                    continue;
                }
                const uint64_t r = hash3(id, floor_div(x * 2 - mid2 + bw * 64, 2 * bw), 3);
                p.put(x, y, r % 3 == 0 ? kBrickOrange : kBrick, y == o.top - 1 ? 3 : (y == o.top - rows + 1 ? 6 : 5));
            }
        return;
    }
    // an arch: its foot over the hole, its back rising to the middle; voussoirs that lean out from the middle, the one in
    // the middle a keystone (of stone) or a brick on end. (On tiles of 16 an arch is a band rising to its keystone, its
    // voussoirs too small to show.)
    const bool stone = kind == Plan::stone_arch;
    const int rise = S.pick(1, 2, 2);
    const int vw = stone ? S.pick(2, 3, 4) : 2;  // the width of a voussoir at its foot
    for (int x = a0; x < a1; ++x) {
        const double t = (x * 2 + 1 - mid2) / static_cast<double>(w);  // -1 to 1 across it
        const int back = static_cast<int>(std::lround(rise * (1.0 - t * t)));
        const bool key = std::abs(x * 2 + 1 - mid2) <= vw;
        const int high = rows + back + (key && stone ? 1 : 0);
        for (int k = 0; k < high; ++k) {
            const int y = o.top - 1 - k;
            // (where it lies across its voussoirs: they lean out from the middle as they rise)
            const double lean = (x * 2 + 1 - mid2) / 2.0 * (1.0 + 0.35 * k / std::max(1, rows));
            const int course = static_cast<int>(std::floor(lean / vw + 0.5));
            const double in = lean - (course - 0.5) * vw;
            const bool joint = !key && !S.small() && in < 1.0 / (1.0 + 0.35 * k / std::max(1, rows));
            if (joint || k == high - 1) {
                p.put(x, y, stone ? kJoint : kMortar, k == high - 1 ? (stone ? 4 : 6) : (stone ? 3 : 4));
                continue;
            }
            if (stone) p.put(x, y, kStonePale, key ? 7 : (k == 0 ? 4 : (k == high - 2 ? 7 : 6)));
            else {
                const uint64_t r = hash3(id, S.small() ? 0 : course, 5);
                p.put(x, y, r % 3 == 0 ? kBrickOrange : (r % 7 == 1 ? kBrickBurnt : kBrick), k == 0 ? 3 : (k == high - 2 ? 6 : 5));
            }
        }
    }
}

// (Tiles of 32: posts of three pixels and a head of four, planks of six. Smaller tiles in proportion; planks of five
// on tiles of 16, two to a leaf.) The door stands back in its frame: its reveal shows along the top of the leaf and down
// its west side, in shade.
void door(const Scale& S, Flat& p, const Opening& o, int wall, int paint_choice) {
    const int x0 = o.cx - o.half, x1 = o.cx + o.half;  // the frame, outside
    const uint8_t frame = wall == 1 ? kStonePale : kBeam;
    const uint8_t leaf = wall == 2 || wall == 3 ? static_cast<uint8_t>(kGreen + paint_choice) : static_cast<uint8_t>(kBoard);
    const int span = o.bottom - o.top;
    const int post = S.px(3), lintel = S.px(4), plank = S.pick(5, S.px(6), 6), hinge = S.px(12);
    const int rt = reveal_top(S), rw = reveal_west(S);
    for (int y = o.top; y < o.bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            const int u = x - x0, v = y - o.top;
            if (u < post || u >= x1 - x0 - post || v < lintel) {
                int tone = u == 0 || v == 0 ? 6 : ((u == x1 - x0 - 1 || (v == lintel - 1 && u >= post && u < x1 - x0 - post)) ? 2 : 4);
                if (u == 1 && v > 0) tone = 5;
                p.put(x, y, frame, tone);
                continue;
            }
            const int lu = u - post, lw = x1 - x0 - 2 * post;
            if (v < lintel + rt || lu < rw) {
                p.put(x, y, frame, v < lintel + rt ? 1 : 2);  // the reveal
                continue;
            }
            int tone = (lu - rw) % plank == plank - 1 ? 2 : ((lu - rw) % plank == 0 ? 5 : 4);  // planks
            if (v < lintel + rt + S.px(2)) tone -= 1;  // the shade under the head
            if ((v == hinge || v == span - hinge) && lu < lw * 2 / 3) p.put(x, y, kIron, lu == lw * 2 / 3 - 1 ? 5 : 3);  // the hinges
            else if ((v == hinge + 1 || v == span - hinge + 1) && lu < lw * 2 / 3) p.put(x, y, leaf, tone - 2);
            else p.put(x, y, leaf, tone);
            if (lu == lw - S.px(4) && (v == span / 2 || v == span / 2 + 1)) p.put(x, y, kIron, v == span / 2 ? 6 : 2);  // the latch
        }
}

// A volume's south face as the screen shows it, in pixels of the rectangle.
struct FaceGeo {
    Projection V;        // the view, in pixels
    int x0 = 0, x1 = 0;  // its walls: columns [x0, x1)
    int foot = 0;        // the row under its foot
    double zw = 0;       // the top of its walls (a lean-to: the high one), in pixels
    double pitch = 0, over = 0;  // its roof's pitch, and the reach of its eaves in pixels: its volume's
    Plan::Top top = Plan::gable_x;
    // the height of the top of its wall over the middle of column x
    double wall_top(int x) const {
        const double c = x + 0.5;
        if (top == Plan::gable_y) return zw + pitch * std::min(c - x0, x1 - c);
        if (top == Plan::lean_e) return zw - pitch * (c - x0);
        if (top == Plan::lean_w) return zw - pitch * (x1 - c);
        return zw;
    }
    // its first row in column x, and the first that shows under its roof (below the eaves before it)
    int first(int x) const { return static_cast<int>(std::ceil(foot - V.rows_up(wall_top(x)) - 0.5)); }
    int shows(int x) const { return static_cast<int>(std::ceil(foot - V.rows_up(wall_top(x)) + south_rows(V, pitch) * over - 0.5)); }
};

// The rows of the screen that a height on a front rises, given in pixels at tiles of 32.
int rows_of(const Projection& V, const Scale& S, double at32) { return static_cast<int>(std::lround(V.rows_up(S.d(at32)))); }

// The openings of the fronts of a volume, in pixels of the rectangle; the door first where it has it.
std::vector<Opening> openings_of(const Scale& S, const Plan& P, int volume, bool dusk) {
    std::vector<Opening> out;
    const double T = S.T;
    const Vol& v = P.volumes[static_cast<std::size_t>(volume)];
    const Projection V = standing_view(P.h * T);
    const int foot = static_cast<int>(std::lround(V.row(V3{0, v.y1 * T, 0})));
    const Nums& K = nums_of(P.architecture);
    // (half the widths of a window of the ground floor and of the upper one, of a door and of a slit: 9, 9, 14 and 4
    // pixels on tiles of 32 in the classic architecture, 4, 4, 7 and 2 on tiles of 16)
    const int half = std::max(2, static_cast<int>(std::lround(K.A.house.window_w * T / 2))), half_up = std::max(2, static_cast<int>(std::lround(K.A.upper.window_w * T / 2)));
    const int half_door = static_cast<int>(std::lround(K.A.house.door_w * T / 2));
    for (const Plan::Front& fr : P.fronts) {
        if (fr.volume != volume) continue;
        if (fr.door) out.insert(out.begin(), Opening{static_cast<int>(std::lround(fr.axis * T)), foot - rows_of(V, S, K.door_top), foot, half_door, true});
        const bool tower = v.role == Plan::tower;
        for (std::size_t i = 0; i < fr.slot.size(); ++i) {
            const int cx = static_cast<int>(std::lround(fr.slot[i] * T));
            if (tower) {
                // slits: narrow and tall, without shutters
                const int sh = std::max(1, static_cast<int>(std::lround(K.A.tower.slit_w * T / 2)));
                if (fr.low[i]) out.push_back({cx, foot - rows_of(V, S, K.slit_low_top), foot - rows_of(V, S, K.slit_low_bottom), sh, false, false, false, dusk && fr.lit_low[i], true});
                if (fr.high[i]) out.push_back({cx, foot - rows_of(V, S, K.slit_high_top), foot - rows_of(V, S, K.slit_high_bottom), sh, false, false, false, dusk && fr.lit_high[i], true});
                continue;
            }
            // (no shutters beside a porch: its posts stand there)
            const bool porch_by = has(P.parts, kPorch) && fr.volume == P.fronts[0].volume && std::fabs(fr.slot[i] - P.door) < 1.5 * K.bay;
            if (fr.low[i]) out.push_back({cx, foot - rows_of(V, S, K.low_top), foot - rows_of(V, S, K.low_bottom), half, false, fr.shutters && !porch_by, fr.boxes, dusk && fr.lit_low[i]});
            if (fr.high[i]) out.push_back({cx, foot - rows_of(V, S, K.high_top), foot - rows_of(V, S, K.high_bottom), half_up, false, fr.shutters, fr.boxes, dusk && fr.lit_high[i]});
        }
        if (fr.gable) {
            // a window in the gable, as tall as it shows under the barge boards
            const double zw = V.rows_up(v.zw * T), shows = V.rows_up(v.pitch * (v.x1 - v.x0) * T / 2) - south_rows(V, v.pitch) * v.over * T;
            const int top = foot - static_cast<int>(std::lround(zw + std::min(V.rows_up(S.d(26)), shows - V.rows_up(S.d(4))))), bottom = foot - static_cast<int>(std::lround(V.rows_up(v.zw * T + S.d(8))));
            out.push_back({static_cast<int>(std::lround((v.x0 + v.x1) / 2 * T)), top, bottom, S.px(7), false, false, false, dusk && fr.gable_lit});
        }
    }
    return out;
}

// Draws the south face of a volume flat: its wall, its frame, its windows and its door, as fronts are drawn.
Flat draw_front(const World& w, int volume) {
    const Scale& S = w.S;
    const Plan& P = w.P;
    const Building& s = w.b;
    const Vol& v = P.volumes[static_cast<std::size_t>(volume)];
    const double T = S.T;
    const Projection& V = w.V;
    FaceGeo g;
    g.V = V;
    g.x0 = static_cast<int>(std::lround(v.x0 * T));
    g.x1 = static_cast<int>(std::lround(v.x1 * T));
    g.foot = static_cast<int>(std::lround(V.row(V3{0, v.y1 * T, 0})));
    g.zw = v.zw * T;
    g.pitch = v.pitch;
    g.over = v.over * T;
    g.top = v.top == Plan::lean_e || v.top == Plan::lean_w || v.top == Plan::gable_y ? v.top : Plan::gable_x;
    int top_y = g.foot;
    for (int x = g.x0; x < g.x1; ++x) top_y = std::min(top_y, g.first(x));
    Flat p(g.x0 - S.px(12), top_y - 2, g.x1 - g.x0 + 2 * S.px(12), g.foot - top_y + 2 + S.px(4));
    const int x0 = g.x0, x1 = g.x1, H = g.foot;
    const int R = static_cast<int>(std::lround(H - V.rows_up(g.zw)));  // the row of the tops of the walls (of the low wall of a lean-to)
    const Nums& K = nums_of(P.architecture);
    const int plinth = rows_of(V, S, K.plinth);
    const auto in_front = [&](int x, int y) { return x >= x0 && x < x1 && y >= g.first(x) && y < H - plinth; };
    const auto layout_at = [&](const Grid& grid, int x, int y) { return patch_at(S, grid, x, y) != 0; };
    const uint64_t seed = hash3(s.seed, volume, 17);
    const int wall = v.wall;
    std::vector<Opening> open = openings_of(S, P, volume, w.dusk);
    // ---- the wall
    if (wall == 0) {
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x)
                if (in_front(x, y)) p.put(x, y, kPlaster, layout_at(w.masses, x, y) ? 5 : 6);
    } else if (wall == 1) {
        // courses of stone, from the foot up
        int y = H - plinth, course = 0;
        while (y > top_y) {
            const int ch = S.px(7) + static_cast<int>(hash3(seed, course, 99) % static_cast<uint64_t>(S.px(3)));
            const int top = std::max(top_y, y - ch);
            int x = x0 - static_cast<int>(hash3(seed, course, 7) % static_cast<uint64_t>(S.px(10))), stone = 0;
            while (x < x1) {
                const uint64_t r = hash3(seed, course, stone++);
                const int sw = S.px(10) + static_cast<int>(r % static_cast<uint64_t>(S.px(11)));
                const uint8_t ramp = (r >> 8) % 7 == 0 ? kStonePale : ((r >> 8) % 7 == 1 ? kStoneWarm : kStone);
                const int shift = static_cast<int>((r >> 16) % 3) - 1;
                for (int yy = top; yy < y; ++yy)
                    for (int xx = std::max(x, x0); xx < std::min(x + sw, x1); ++xx) {
                        if (!in_front(xx, yy)) continue;
                        if (yy == y - 1 || xx == x + sw - 1) {
                            p.put(xx, yy, kJoint, 3);
                            continue;
                        }
                        int tone = 5 + shift - (layout_at(w.masses, xx, yy) ? 1 : 0);
                        if (yy == top || !in_front(xx, yy - 1)) tone += 1;
                        else if (yy == y - 2) tone -= 1;
                        if (xx == x) tone += 1;
                        else if (xx == x + sw - 2) tone -= 1;
                        p.put(xx, yy, ramp, tone);
                    }
                x += sw;
            }
            y = top;
            ++course;
        }
    } else if (wall == 2) {
        // (courses of four rows on tiles of 32, three on smaller ones; bricks in proportion)
        const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10), bond = bl / 2;
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (!in_front(x, y)) continue;
                const int vv = H - plinth - 1 - y;  // rows up from the plinth
                const int course = vv / bc, lv = vv % bc;
                const int u = x - x0 + (course % 2) * bond;
                const int brick = u / bl, lu = u % bl;
                if (lv == bc - 1 || lu == bl - 1) {
                    p.put(x, y, kMortar, 5);
                    continue;
                }
                const uint64_t r = hash3(seed, course, brick);
                const uint8_t ramp = r % 9 == 0 ? kBrickBurnt : (r % 9 == 1 ? kBrickOrange : kBrick);
                const int tone = (lv == bc - 2 ? 6 : (lv == 0 ? 4 : 5)) + ((r >> 8) % 3 == 0 ? -1 : 0) - (layout_at(w.masses, x, y) ? 1 : 0);
                p.put(x, y, ramp, tone);
            }
    } else {
        const int bh = S.px(6), gb = S.px(7), cb = S.px(4);  // a board; the gable's upright boards; the boards at the corners
        const int mid = (x0 + x1) / 2;
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (!in_front(x, y)) continue;
                if (y < R && g.top == Plan::gable_y) {
                    // the gable: upright boards with battens
                    const int lu = floor_mod(x - mid, gb);
                    p.put(x, y, kBoard, lu == 0 ? 6 : (lu == gb - 1 ? 3 : 5));
                    continue;
                }
                const int vv = (H - plinth - 1 - y) % bh;  // from the foot of each board
                const int tone = vv == bh - 1 ? 6 : (vv == 0 ? 2 : (vv == 1 && bh > 3 ? 4 : 5));
                const uint64_t r = hash3(seed, (H - plinth - 1 - y) / bh, x / S.px(40));
                p.put(x, y, (r & 3) == 0 ? kBoardPale : kBoard, tone - (layout_at(w.masses, x, y) && vv > 1 ? 1 : 0));
            }
        for (int side = 0; side < 2; ++side)
            for (int y = top_y; y < H - plinth; ++y)
                for (int k = 0; k < cb; ++k) {
                    const int x = side == 0 ? x0 + k : x1 - cb + k;
                    if (in_front(x, y) && (y >= R || g.top != Plan::gable_y)) p.put(x, y, kBoardPale, k == 0 ? 6 : (k == cb - 1 ? 3 : 5));
                }
    }
    // ---- quoins of stone at the corners (of stone, and of some brick), long and short in turn
    if (v.quoins && (wall == 1 || wall == 2)) {
        int qy = H - plinth, q = 0;
        while (qy > std::min(R, top_y + S.px(8))) {
            const int top = qy - S.px(8);
            const int qw = q % 2 ? S.px(9) : S.px(15);
            for (int side = 0; side < 2; ++side)
                for (int yy = top; yy < qy; ++yy)
                    for (int k = 0; k < std::min(qw, (x1 - x0) / 3); ++k) {
                        const int xx = side == 0 ? x0 + k : x1 - 1 - k;
                        if (!in_front(xx, yy)) continue;
                        if (yy == qy - 1 || k == qw - 1) {
                            p.put(xx, yy, kJoint, 3);
                            continue;
                        }
                        int tone = yy == top ? 7 : (yy == qy - 2 ? 5 : 6);
                        if (k == 0) tone = side == 0 ? 7 : 4;
                        p.put(xx, yy, kStonePale, tone);
                    }
            qy = top;
            ++q;
        }
    }
    // ---- over the windows, their heads
    for (const Opening& o : open) head(S, p, o, v.head, hash3(seed, o.cx, o.top));
    {  // the plinth: a course of stones
        int x = x0, stone = 0;
        while (x < x1) {
            const uint64_t r = hash3(seed, 777, stone++);
            const int sw = S.px(9) + static_cast<int>(r % static_cast<uint64_t>(S.px(9)));
            for (int y = H - plinth; y < H; ++y)
                for (int xx = x; xx < std::min(x + sw, x1); ++xx) {
                    if (xx == x + sw - 1 || y == H - plinth) {
                        p.put(xx, y, kJoint, y == H - plinth ? 2 : 3);
                        continue;
                    }
                    int tone = y == H - plinth + 1 ? 6 : (y == H - 1 ? 3 : 5);
                    if (xx == x) tone += 1;
                    p.put(xx, y, kStone, tone - static_cast<int>((r >> 8) % 2));
                }
            x += sw;
        }
    }
    // ---- the frame of a framed wall: posts, rails, braces
    if (wall == 0) {
        const int cp = S.px(4), ip = S.px(3), beam = S.px(4), rail = S.px(3), bt = S.px(3);
        const int sill_beam = H - plinth - beam;
        int head = H;  // the first row under the eaves
        for (int x = x0; x < x1; ++x) head = std::min(head, g.top == Plan::gable_y ? R + static_cast<int>(std::lround(south_rows(V, g.pitch) * g.over)) : g.shows(x));
        if (g.top == Plan::gable_y) head = R;
        if (g.top == Plan::lean_e || g.top == Plan::lean_w) head = std::max(head, R - S.px(4));
        std::vector<int> posts = {x0, x1 - cp};
        std::vector<int> slots;
        for (const Plan::Front& fr : P.fronts)
            if (fr.volume == volume)
                for (const double sl : fr.slot) slots.push_back(static_cast<int>(std::lround(sl * T)));
        std::sort(slots.begin(), slots.end());
        const int bay = static_cast<int>(std::lround(K.bay * T));  // (from one place for a window to the next: a tile, in the classic architecture)
        for (std::size_t i = 0; i + 1 < slots.size(); ++i)
            if (slots[i + 1] - slots[i] <= bay + 1) posts.push_back((slots[i] + slots[i + 1]) / 2 - ip / 2);
        for (const int sl : slots) {
            posts.push_back(sl - bay / 2 - ip / 2);
            posts.push_back(sl + bay / 2 - ip / 2);
        }
        std::sort(posts.begin(), posts.end());
        posts.erase(std::unique(posts.begin(), posts.end()), posts.end());
        posts.erase(std::remove_if(posts.begin(), posts.end(),
                                   [&](int x) { return x < x0 || x > x1 - cp || (x > x0 && x < x0 + S.px(6)) || (x < x1 - cp && x > x1 - S.px(10)); }),
                    posts.end());
        for (std::size_t i = 1; i + 1 < posts.size(); ++i)  // posts that crowd each other
            if (posts[i + 1] - posts[i] < S.px(6)) posts.erase(posts.begin() + static_cast<long>(i + 1)), --i;
        struct Storey {
            int top, bottom, lintel, sill;
        };
        std::vector<Storey> st;
        const int floor = H - rows_of(V, S, K.floor_top), jetty = S.px(5);  // the top of the ground floor; the beam the upper one stands on
        if (v.storeys != 2) st.push_back({head, sill_beam, H - rows_of(V, S, K.low_top) - rail, H - rows_of(V, S, K.low_bottom)});
        else {
            st.push_back({floor, sill_beam, H - rows_of(V, S, K.low_top) - rail, H - rows_of(V, S, K.low_bottom)});
            st.push_back({head, floor - jetty, H - rows_of(V, S, K.high_top) - rail, H - rows_of(V, S, K.high_bottom)});
        }
        const auto brace = [&](int ax, int ay, int bx, int by) {
            const int len = std::max(std::abs(bx - ax), std::abs(by - ay));
            for (int k = 0; k <= len; ++k) {
                const int x = ax + (len ? (bx - ax) * k / len : 0), y = ay + (len ? (by - ay) * k / len : 0);
                for (int t = 0; t < bt; ++t)
                    if (in_front(x + t, y)) p.put(x + t, y, kBeam, t == 0 ? 5 : (t == bt - 1 ? 2 : 4));
            }
        };
        // which way the braces lean in each panel: two rows of a rule that keeps them mirrored about the middle
        const int panels = static_cast<int>(posts.size()) - 1;
        const uint64_t brace_bits = hash3(s.seed, volume, 31);
        int rule = 90;
        for (const Plan::Front& fr : P.fronts)
            if (fr.volume == volume) rule = fr.rule;
        const std::vector<uint8_t> lean_a = symmetric_row(std::max(panels, 1), rule, 1, brace_bits);
        const std::vector<uint8_t> lean_b = symmetric_row(std::max(panels, 1), rule, 2, brace_bits >> 8);
        const int middle = (x0 + x1) / 2;
        for (const Storey& f : st) {
            for (int k = 0; k < panels; ++k) {
                const int a = posts[static_cast<std::size_t>(k)] + (posts[static_cast<std::size_t>(k)] == x0 ? cp : ip), b = posts[static_cast<std::size_t>(k) + 1];
                if (b - a < S.px(8)) continue;
                bool held = false;
                for (const Opening& o : open) held = held || (o.cx + o.half + S.px(7) > a && o.cx - o.half - S.px(7) < b && o.top < f.bottom && o.bottom > f.top);
                if (held) continue;
                const int code = lean_a[static_cast<std::size_t>(k)] * 2 + lean_b[static_cast<std::size_t>(k)];
                const bool left = (a + b) / 2 < middle;
                // 0: leaning out from the middle; 1: toward it; 2: a cross; 3: as 0
                const bool down_right = code == 1 ? !left : left;
                if (code == 2 || down_right) brace(a, f.top + beam, b - bt, f.bottom - 1);
                if (code == 2 || !down_right) brace(b - bt, f.top + beam, a, f.bottom - 1);
            }
            for (const int ry : {f.lintel, f.sill}) timber_member(p, x0, ry, x1, ry + rail, false);
            timber_member(p, x0, f.top, x1, f.top + beam, false);
        }
        if (v.storeys == 2) {
            timber_member(p, x0, floor - jetty, x1, floor, false);
            for (int x = x0 + S.px(5); x < x1 - S.px(5); x += S.px(8)) p.rect(x, floor - S.px(3), x + S.px(3), floor - 1, kBeam, 2);  // the ends of the joists
        }
        timber_member(p, x0, sill_beam, x1, sill_beam + beam, false);
        for (const int x : posts) timber_member(p, x, head, x + (x == x0 || x == x1 - cp ? cp : ip), sill_beam, true);
        if (g.top == Plan::gable_y && x1 - x0 >= S.px(40)) {
            // the gable: a tie beam, a king post, and two struts out to the barge boards
            const int mid = (x0 + x1) / 2;
            timber_member(p, x0, R, x1, R + beam, false);
            timber_member(p, mid - ip / 2, top_y, mid - ip / 2 + ip, R, true);
            const int q = (mid - x0) / 2;
            brace(mid - q - bt, g.first(mid - q) + S.px(6), mid - ip / 2 - bt + 1, R - 1);
            brace(mid + q, g.first(mid + q) + S.px(6), mid + ip / 2, R - 1);
        }
        // The plaster lies a little behind the timber, in its shade below it and to its right. On an old house some
        // has fallen away from the wattle.
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (p.get(x, y).ramp != kPlaster) continue;
                if (w.weather >= 2 && layout_at(w.fallen, x, y)) {
                    const bool rim = p.get(x, y - 1).ramp != kWattle && p.get(x, y - 1).ramp == kPlaster;
                    p.put(x, y, kWattle, rim ? 2 : ((x + 2 * y) % 5 < 2 ? 3 : 5));
                    continue;
                }
                if (p.get(x, y - 1).ramp == kBeam || p.get(x - 1, y).ramp == kBeam) p.shade(x, y, -1);
            }
    }
    for (const Opening& o : open) {
        if (o.door) door(S, p, o, wall, s.paint);
        else window(S, p, o, wall, s.paint, hash3(s.seed, o.cx, o.top));
    }
    // ---- icicles under the eaves in a hard winter, where a chaotic rule (30) says, of a length it says too
    if (w.snowy && g.top != Plan::gable_y) {
        std::vector<uint8_t> start(static_cast<std::size_t>(x1 - x0), 0);
        for (int x = x0; x < x1; ++x) start[static_cast<std::size_t>(x - x0)] = static_cast<uint8_t>(hash3(s.seed, x, 31) & 1);
        const Grid rule30 = elementary(30, start, 6);
        for (int x = x0 + 1; x < x1 - 1; ++x) {
            const int c = x - x0;
            if (!rule30.get(c, 5) || rule30.get(c - 1, 5)) continue;
            int len = 0;
            for (int r = 0; r < 4; ++r) len += rule30.get(c, r);
            len = S.px(2) + len * S.T / 32;
            const int top = g.shows(x);
            for (int k = 0; k < len; ++k) p.put(x, top + k, kIce, k == 0 ? 7 : (k + 1 == len ? 4 : 6));
        }
    }
    return p;
}

// The wall of a round tower, by where a point lies on it: courses of stone or brick round it (the front halves of
// circles on the screen), or plaster; its slits on its axis.
Paint tower_wall(const World& w, const Vol& v, const Surf& f, const Flat& slits) {
    const Scale& S = w.S;
    if (f.face == Face::top) return Paint{kStonePale, 6};
    const int x = f.sx, y = f.sy;
    const Ink k = slits.get(x, y);
    if (k.ramp != kAir) return Paint{k.ramp, k.tone};
    const int band = f.band;  // 4 its front, 6 its west, 3 its east
    const int light = band >= 6 ? 1 : (band <= 3 ? -1 : 0);
    const double u = f.u, h = f.v;
    const uint64_t seed = hash3(w.b.seed, 0x707e, 1);
    const double plinth = S.d(nums_of(w.P.architecture).plinth);
    if (h < plinth) {
        // its plinth
        const int stone = floor_div(static_cast<int>(std::floor(u)) + 4096, S.px(14));
        return Paint{kStone, (h > plinth - 1 ? 6 : 4) + light - static_cast<int>(hash3(seed, stone, 77) & 1)};
    }
    if (v.wall == 2) {
        const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10);
        const int course = static_cast<int>(std::floor(h / bc)), lv = static_cast<int>(std::floor(h)) % bc;
        const int uu = static_cast<int>(std::floor(u)) + 4096 + (course % 2) * bl / 2;
        if (lv == 0 || uu % bl == 0) return Paint{kMortar, 5 + light};
        return Paint{kBrick, 5 + light - static_cast<int>(hash3(seed, course, uu / bl) % 3 == 0)};
    }
    if (v.wall == 0 || v.wall == 3) return Paint{kPlaster, 5 + light - (w.at(w.masses, x, y) ? 1 : 0)};
    const int ch = S.px(8);
    const int course = static_cast<int>(std::floor(h / ch)), lv = static_cast<int>(std::floor(h)) % ch;
    const int sl = S.px(14) + static_cast<int>(hash3(seed, course, 3) % static_cast<uint64_t>(S.px(6)));
    const int uu = static_cast<int>(std::floor(u)) + 4096 + static_cast<int>(hash3(seed, course, 5) % static_cast<uint64_t>(sl));
    if (lv == 0 || uu % sl == 0) return Paint{kJoint, 3 + light};
    const uint64_t r = hash3(seed, course, uu / sl);
    const uint8_t ramp = r % 7 == 0 ? kStonePale : (r % 7 == 1 ? kStoneWarm : kStone);
    return Paint{ramp, (lv == ch - 1 ? 6 : 5) + light - static_cast<int>((r >> 8) % 2)};
}

// The window of a dormer, in pixels of the rectangle: in the middle of its front, over its foot.
Opening dormer_window(const Scale& S, const Plan& P, std::size_t i, bool dusk) {
    const Plan::Dormer& d = P.dormers[i];
    const double T = S.T;
    const Projection V = standing_view(P.h * T);
    const int foot = static_cast<int>(std::lround(V.row(V3{0, d.y1 * T, d.foot * T})));
    // (in the classic architecture: from 3 to 13 pixels over its foot on tiles of 32, 10 wide there, 8 at 24 and 6 at 16)
    const Nums& K = nums_of(P.architecture);
    Opening o{static_cast<int>(std::lround((d.x0 + d.x1) / 2 * T)), foot - rows_of(V, S, K.dormer_h * 32.0 - 3), foot - rows_of(V, S, 3),
              static_cast<int>(std::lround(K.dormer_w * T / 4))};
    o.lit = dusk && d.lit;
    return o;
}

// The front of a dormer drawn flat: boards (on a house of timber or of boards) or the wall of the house, upright boards
// in its gable, and its window.
Flat draw_dormer_front(const World& w, std::size_t i, int wall) {
    const Scale& S = w.S;
    const Plan::Dormer& d = w.P.dormers[i];
    const double T = S.T;
    const Projection& V = w.V;
    FaceGeo g;
    g.V = V;
    g.x0 = static_cast<int>(std::lround(d.x0 * T));
    g.x1 = static_cast<int>(std::lround(d.x1 * T));
    g.foot = static_cast<int>(std::lround(V.row(V3{0, d.y1 * T, d.foot * T})));
    g.zw = (d.zw - d.foot) * T;
    g.pitch = w.P.volumes[static_cast<std::size_t>(d.volume)].pitch;
    g.over = S.d(2);
    g.top = Plan::gable_y;
    int top_y = g.foot;
    for (int x = g.x0; x < g.x1; ++x) top_y = std::min(top_y, g.first(x));
    Flat p(g.x0 - S.px(4), top_y - 2, g.x1 - g.x0 + 2 * S.px(4), g.foot - top_y + 2 + S.px(6));
    const int R = static_cast<int>(std::lround(g.foot - V.rows_up(g.zw)));  // the tops of its walls
    const uint64_t seed = hash3(w.b.seed, static_cast<int64_t>(i), 0xd0);
    const int bh = S.px(5), gb = S.px(5), mid = (g.x0 + g.x1) / 2;
    for (int y = top_y; y < g.foot + S.px(4); ++y)
        for (int x = g.x0; x < g.x1; ++x) {
            if (y < g.first(x)) continue;
            if (y < R) {
                const int lu = floor_mod(x - mid, gb);
                p.put(x, y, kBoard, lu == 0 ? 6 : (lu == gb - 1 ? 3 : 5));  // its gable: upright boards
                continue;
            }
            const int vv = floor_mod(g.foot - 1 - y, bh);
            if (wall == 1) {
                const int course = floor_div(g.foot - 1 - y, S.px(7)), lv = floor_mod(g.foot - 1 - y, S.px(7));
                const int u = x - g.x0 + static_cast<int>(hash3(seed, course, 1) % 7);
                p.put(x, y, lv == 0 || u % S.px(12) == 0 ? kJoint : kStone, lv == 0 || u % S.px(12) == 0 ? 3 : (lv == S.px(7) - 1 ? 6 : 5));
            } else if (wall == 2) {
                const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10);
                const int course = floor_div(g.foot - 1 - y, bc), lv = floor_mod(g.foot - 1 - y, bc), lu = floor_mod(x - g.x0 + (course % 2) * bl / 2, bl);
                p.put(x, y, lv == bc - 1 || lu == bl - 1 ? kMortar : kBrick, lv == bc - 1 || lu == bl - 1 ? 5 : (lv == bc - 2 ? 6 : 5));
            } else {
                p.put(x, y, kBoard, vv == bh - 1 ? 6 : (vv == 0 ? 2 : 5));  // boards
            }
        }
    window(S, p, dormer_window(S, w.P, i, w.dusk), wall, w.b.paint, hash3(w.b.seed, static_cast<int64_t>(i), 0xd1));
    return p;
}

// The sizes of what stands out of the fronts, on tiles of S.T pixels: how far a sill stands out and how thick it is, how
// far it reaches past its hole; how far a string course and a plinth stand out; how far a hood stands out and how thick
// it is. (A thing that stands out s throws its shadow on the front 2 s rows below itself: see front_light.)
struct DressSizes {
    double sill_out, sill_thick, sill_reach, course_out, course_high, plinth_out, hood_out, hood_thick;
    explicit DressSizes(const Scale& S)
        : sill_out(S.pick(0.5, 1.0, 1.25)), sill_thick(S.pick(1.0, 1.25, 2.0)), sill_reach(S.px(2)), course_out(S.pick(1.0, 1.25, 1.5)), course_high(S.d(4)),
          plinth_out(S.pick(1.0, 1.5, 2.0)), hood_out(S.d(5)), hood_thick(S.d(3)) {}
};

// What stands out of the fronts of a house (see HouseDress), in pixels of its rectangle on tiles of S.T pixels.
HouseDress dress_of(const Scale& S, const Plan& P) {
    HouseDress out;
    const double T = S.T;
    const Projection V = standing_view(P.h * T);
    const DressSizes D(S);
    const Nums& K = nums_of(P.architecture);
    const double door_half = S.d(K.A.house.door_w * 16.0);  // (half the door's width: 14 pixels on tiles of 32 in the classic architecture)
    const auto box = [](double x0, double y0, double z0, double x1, double y1, double z1, int volume) {
        HouseBox b;
        b.x0 = x0, b.y0 = y0, b.z0 = z0, b.x1 = x1, b.y1 = y1, b.z1 = z1, b.volume = volume;
        return b;
    };
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        if (v.role == Plan::behind || v.role == Plan::porch || v.top == Plan::cone) continue;  // (no front of its own)
        const int kv = static_cast<int>(k);
        const double foot = V.row(V3{0, v.y1 * T, 0}), y1 = v.y1 * T;
        int dx0 = 0, dx1 = 0;
        for (const Opening& o : openings_of(S, P, kv, false)) {
            if (o.door) dx0 = o.cx - o.half, dx1 = o.cx + o.half;
            if (o.door || o.slit || !P.sills) continue;
            const double zt = foot - o.bottom;
            out.sills.push_back(box(o.cx - o.half - D.sill_reach, y1, zt - D.sill_thick, o.cx + o.half + D.sill_reach, y1 + D.sill_out, zt, kv));
        }
        if (v.course) out.courses.push_back(box(v.x0 * T, y1, S.d(K.floor_top), v.x1 * T, y1 + D.course_out, S.d(K.floor_top) + D.course_high, kv));
        if (v.plinth) {
            const double zp = static_cast<double>(rows_of(V, S, K.plinth)), a = v.x0 * T, b = v.x1 * T;
            if (dx1 > dx0) {
                if (dx0 - a > 0.5) out.plinths.push_back(box(a, y1, 0, dx0, y1 + D.plinth_out, zp, kv));
                if (b - dx1 > 0.5) out.plinths.push_back(box(dx1, y1, 0, b, y1 + D.plinth_out, zp, kv));
            } else {
                out.plinths.push_back(box(a, y1, 0, b, y1 + D.plinth_out, zp, kv));
            }
        }
    }
    for (std::size_t i = 0; i < P.dormers.size() && P.sills; ++i) {
        const Plan::Dormer& d = P.dormers[i];
        const Opening o = dormer_window(S, P, i, false);
        const double zt = V.row(V3{0, d.y1 * T, 0}) - o.bottom;
        out.sills.push_back(box(o.cx - o.half - D.sill_reach, d.y1 * T, zt - D.sill_thick, o.cx + o.half + D.sill_reach, d.y1 * T + D.sill_out, zt, 100 + static_cast<int>(i)));
    }
    if (P.fronts.empty()) return out;
    // before the door, one step or two; over it, on a house without a porch, a hood on two brackets or a small canopy,
    // raised as many rows as standing out brings it down, so that it shows a row over the door's head
    const Plan::Front& fr = P.fronts[0];
    const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
    const double dx = fr.axis * T, half = door_half + S.d(2), y1 = v.y1 * T, rise = S.d(3);
    const double tread = V.run_of_rows(has(P.parts, kPorch) ? S.d(4) : S.d(5));  // (as many rows of its top show)
    if (P.steps == 2) {
        out.steps.push_back(box(dx - half - S.d(2), y1, 0, dx + half + S.d(2), y1 + 2 * tread, rise, fr.volume));
        out.steps.push_back(box(dx - half, y1, rise, dx + half, y1 + tread, 2 * rise, fr.volume));
    } else {
        out.steps.push_back(box(dx - half, y1, 0, dx + half, y1 + tread, rise, fr.volume));
    }
    // (the height of the top of the door's frame over its foot)
    const double z_head = static_cast<double>(rows_of(V, S, K.door_top)) + (V.row(V3{0, y1, 0}) - static_cast<double>(std::lround(V.row(V3{0, y1, 0}))));
    const double hw = door_half + S.d(4);
    if (P.over_door == Plan::hood) {
        const double zb = z_head + V.height_of_rows(V.rows_back(D.hood_out)) + S.d(1);
        out.hoods.push_back(box(dx - hw, y1, zb, dx + hw, y1 + D.hood_out, zb + D.hood_thick, fr.volume));
        for (const double bx : {dx - hw + S.d(1), dx + hw - S.d(3)}) out.brackets.push_back(box(bx, y1, zb - S.d(6), bx + S.d(2), y1 + D.hood_out * 0.75, zb, fr.volume));
    } else if (P.over_door == Plan::canopy) {
        // (its slab rises 0.6 of its run back to the wall; its eaves, at the front, show a row over the head of the door)
        const double y_front = y1 + S.d(7) + S.d(1), z_eaves = z_head + V.rows_back(y_front - y1) + 1.0;
        out.canopy = true;
        out.canopy_slab = box(dx - hw, y1, z_eaves, dx + hw, y_front, z_eaves + 0.6 * (y_front - y1), fr.volume);
        for (const double bx : {dx - hw + S.d(1), dx + hw - S.d(3)})
            out.brackets.push_back(box(bx, y1, out.canopy_slab.z1 - S.d(7), bx + S.d(2), y1 + S.d(5), out.canopy_slab.z1 - S.d(1), fr.volume));
    }
    return out;
}

void draw_house(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade = true) {
    const Plan P = plan_house(s);
    const Nums& K = nums_of(P.architecture);
    const World w(S, s, P, tint, weather);
    const double T = S.T;
    const Projection& V = w.V;
    Solids so(p, V);
    // What each shape is: where roofs meet, and which light shades it. (Its volume: of a dormer 100 and up, of a chimney
    // 200 and up, so that each is a part of its own.)
    enum class Part : uint8_t { wall, roof, cap, chimney, dormer, gutter, pipe, dress };
    struct Of {
        Part part;
        int volume;
    };
    std::vector<Of> of;
    const auto tag = [&](Part part, int volume) {
        while (static_cast<int>(of.size()) < so.count()) of.push_back({part, volume});
    };
    std::vector<Roofing> roofings;
    roofings.reserve(P.volumes.size());
    for (std::size_t k = 0; k < P.volumes.size(); ++k) roofings.emplace_back(S, P.volumes[k].roof, hash3(s.seed, static_cast<int64_t>(k), 0x2f));
    std::vector<Flat> fronts(P.volumes.size());
    std::vector<RoofSkin> skins(P.volumes.size());
    const auto skin_for = [&](RoofSkin& sk, const Vol& v, int index, const Roofing& roofing, double over, double thick) {
        sk.w = &w, sk.v = &v, sk.index = index, sk.roofing = &roofing, sk.pitch = v.pitch;
        sk.over = over, sk.thick = thick;
        sk.X0 = v.x0 * T - sk.over, sk.X1 = v.x1 * T + sk.over, sk.Y0 = v.y0 * T - sk.over, sk.Y1 = v.y1 * T + sk.over;
        sk.xc = (v.x0 + v.x1) * T / 2;
        sk.ze = v.zw * T + sk.thick - v.pitch * sk.over;
        if (v.top == Plan::lean_e) sk.ze = v.zw * T + sk.thick - v.pitch * (sk.X1 - v.x0 * T);
        if (v.top == Plan::lean_w) sk.ze = v.zw * T + sk.thick - v.pitch * (v.x1 * T - sk.X0);
    };
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        if (v.role != Plan::behind && v.role != Plan::porch && v.top != Plan::cone) fronts[k] = draw_front(w, static_cast<int>(k));
        skin_for(skins[k], v, static_cast<int>(k), roofings[k], K.over * T, K.thick * T);
    }
    const auto roof_of = [&](const Vol& v, double over, double thick) {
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
        r.over = over;
        r.thick = thick;
        return r;
    };
    const auto snowed = [&](const Surf& f) { return w.snowy && f.face == Face::top; };
    // ---- the volumes: walls under their roofs
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        const int kv = static_cast<int>(k);
        const Flat& front = fronts[k];
        const auto wall_skin = [&front, &v](const Surf& f) -> Paint {
            if (f.face == Face::south) {
                const Ink k = front.get(f.sx, f.sy);
                if (k.ramp != kAir) return Paint{k.ramp, k.tone};
            }
            return Paint{wall_stuff(v.wall), 4};
        };
        if (v.role == Plan::porch) {
            // a porch: two posts, a beam across them, its gable boarded, a roof running back into the wall behind
            const double zp = v.zw * T, post = S.d(4), beam = S.d(5), y1 = v.y1 * T, x0 = v.x0 * T, x1 = v.x1 * T;
            const auto timber = [&snowed](const Surf& f) -> Paint {
                if (f.face == Face::top) return snowed(f) ? Paint{kSnow, 7} : Paint{kBeam, 6};
                return Paint{kBeam, f.u < 1.0 ? 6 : 4};
            };
            so.box(V3{x0, y1 - post, 0}, V3{x0 + post, y1, zp - beam}, timber);
            so.box(V3{x1 - post, y1 - post, 0}, V3{x1, y1, zp - beam}, timber);
            so.box(V3{x0, y1 - post, zp - beam}, V3{x1, y1, zp}, [](const Surf& f) -> Paint { return Paint{kBeam, f.face == Face::top ? 6 : (f.v < 1.0 ? 2 : 4)}; });
            tag(Part::dress, kv);
            Roof gable = roof_of(v, K.over * T, K.thick * T);
            gable.y0 = y1 - S.d(2);
            const double mid = (x0 + x1) / 2, gb = S.px(7);
            add_walls(so, gable, zp, [mid, gb](const Surf& f) -> Paint {
                const int lu = floor_mod(static_cast<int>(std::floor(f.p.x - mid)), static_cast<int>(gb));
                if (f.face != Face::south) return Paint{kBoard, 4};
                return Paint{kBoard, lu == 0 ? 6 : (lu == static_cast<int>(gb) - 1 ? 3 : 5)};
            });
            tag(Part::wall, kv);
            add_roof(so, roof_of(v, K.over * T, K.thick * T), std::cref(skins[k]));
            tag(Part::roof, kv);
            continue;
        }
        if (v.top == Plan::cone) {
            // a round tower: a cylinder of stone or brick under a cone
            const double cx = (v.x0 + v.x1) * T / 2, cy = (v.y0 + v.y1) * T / 2, r = (v.x1 - v.x0) * T / 2;
            Flat slits(static_cast<int>(cx) - S.T, static_cast<int>(V.row(V3{cx, cy, v.zw * T})) - 2, 2 * S.T, static_cast<int>(V.rows_up(v.zw * T) + V.rows_back(r)) + 4);
            const std::vector<Opening> open = openings_of(S, P, kv, w.dusk);
            for (const Opening& o : open) window(S, slits, o, v.wall, s.paint, hash3(s.seed, o.cx, o.top));
            so.cylinder(V3{cx, cy, 0}, r, v.zw * T, [&w, &v, &slits](const Surf& f) { return tower_wall(w, v, f, slits); });
            tag(Part::wall, kv);
            add_cone_roof(so, cx, cy, r, v.zw * T, v.pitch, K.over * T, K.thick * T, std::cref(skins[k]));
            tag(Part::roof, kv);
            continue;
        }
        const Roof r = roof_of(v, K.over * T, K.thick * T);
        add_walls(so, r, 0, wall_skin);
        tag(Part::wall, kv);
        add_roof(so, r, std::cref(skins[k]));
        tag(Part::roof, kv);
    }
    // ---- the caps along every ridge and hip (a lean-to has none, a cone its point): a round whose middle lies a little
    // under the ridge, of capping tiles, a roll of lead or a ridge of straw
    const double cap_r = kHouseCapR * T, cap_sink = kHouseCapSink * T;
    const int cap_roof = P.volumes[0].roof;
    const auto cap_skin = [&](const Surf& f) -> Paint {
        // (by the band of its angle to the light: its top catches the light, its sides fall away)
        const int tone = f.band >= 7 ? 7 : (f.band >= 6 ? 6 : (f.band >= 5 ? 5 : (f.band >= 4 ? 4 : 3)));
        if (w.snowy && f.n.z > 0.35) return Paint{kSnow, f.n.z > 0.8 ? 7 : 6};
        if (f.face == Face::south) return Paint{P.cap == Plan::lead ? static_cast<uint8_t>(kTin) : (P.cap == Plan::straw ? static_cast<uint8_t>(kThatchDark) : roof_main(cap_roof)), 5};
        if (P.cap == Plan::lead) return Paint{kTin, tone};
        if (P.cap == Plan::straw) return Paint{f.band >= 6 ? kThatch : kThatchDark, tone};
        return Paint{roof_main(cap_roof), tone};
    };
    const auto caps_of = [&](const Roof& r, int volume) {
        const double X0 = r.x0 - r.over, X1 = r.x1 + r.over, Y0 = r.y0 - r.over, Y1 = r.y1 + r.over, ze = r.eaves(), zr = r.ridge() - cap_sink;
        const double xc = (r.x0 + r.x1) / 2, yc = (r.y0 + r.y1) / 2;
        switch (r.kind) {
            case Roof::gable_x: so.lying(V3{X0, yc, zr}, V3{X1, yc, zr}, cap_r, cap_skin); break;
            case Roof::gable_y: so.lying(V3{xc, Y0, zr}, V3{xc, Y1, zr}, cap_r, cap_skin); break;
            case Roof::hip: {
                // (each hip from its corner of the eaves, less a step of 1.5 of the cap's radius up it, so that the round
                // end of its cap stays within the eaves, to the end of the ridge: hip_cap_step)
                const double X = X1 - X0, Y = Y1 - Y0, h = std::min(X, Y) / 2, z0 = ze - cap_sink, in = hip_cap_step(cap_r, r.pitch);
                const auto hip = [&](double cx, double cy, double ex, double ey) {
                    const double sx = ex > cx ? 1 : -1, sy = ey > cy ? 1 : -1;
                    so.rod(V3{cx + sx * in, cy + sy * in, z0 + r.pitch * in}, V3{ex, ey, zr}, cap_r, cap_skin);
                };
                if (X >= Y) {
                    if (X - Y > 1e-6) so.lying(V3{X0 + h, yc, zr}, V3{X1 - h, yc, zr}, cap_r, cap_skin);
                    for (const double y : {Y0, Y1}) {
                        hip(X0, y, X0 + h, yc);
                        hip(X1, y, X1 - h, yc);
                    }
                } else {
                    so.lying(V3{xc, Y0 + h, zr}, V3{xc, Y1 - h, zr}, cap_r, cap_skin);
                    for (const double x : {X0, X1}) {
                        hip(x, Y0, xc, Y0 + h);
                        hip(x, Y1, xc, Y1 - h);
                    }
                }
                break;
            }
            default: break;
        }
        tag(Part::cap, volume);
    };
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        if (v.top == Plan::cone || v.top == Plan::lean_e || v.top == Plan::lean_w) continue;
        caps_of(roof_of(v, K.over * T, K.thick * T), static_cast<int>(k));
    }
    // ---- the chimneys: a box of brick under a cap of stone, its flue a dark slot in the cap's top (never a dot)
    double flue_x = 0, flue_y = 0;
    for (std::size_t c = 0; c < P.chimneys.size(); ++c) {
        const Plan::Chimney& ch = P.chimneys[c];
        const double cx = ch.x * T, cy = ch.y * T, hw = K.chimney_w * T / 2, hd = K.chimney_d * T / 2;
        const double top = ch.top * T, cap = S.d(3), lip = S.d(1);
        const int bc = S.pick(3, 3, 4), bl = S.pick(4, 5, 6);  // a course of its bricks, a brick
        so.box(V3{cx - hw, cy - hd, ch.foot * T}, V3{cx + hw, cy + hd, top - cap}, [=](const Surf& f) -> Paint {
            const int u = static_cast<int>(std::floor(f.u)), vv = static_cast<int>(std::floor(top - cap - f.p.z));
            const int course = floor_div(vv, bc), lv = floor_mod(vv, bc);
            const int lu = floor_mod(u + (course % 2) * (bl / 2), bl);
            if (lv == bc - 1 || lu == bl - 1) return Paint{kMortar, 4};
            int tone = lv == 0 ? 6 : 5;
            if (f.u < S.d(3)) tone += 1;
            else if (f.u >= 2 * hw - S.d(3)) tone -= 2;
            return Paint{kBrick, tone};
        });
        // (across its top, north and south, in pixels of the ground: a row of the screen is `row` of them)
        const bool snowy = w.snowy;
        const double row = V.run_of_rows(1.0), lip_y = lip * row, in = S.d(2) * row, side = S.pick(1.0, 2.0, 3.0);
        so.box(V3{cx - hw - lip, cy - hd - lip_y, top - cap}, V3{cx + hw + lip, cy + hd + lip_y, top}, [=](const Surf& f) -> Paint {
            if (f.face == Face::south) {
                if (snowy && f.v > cap - 1) return Paint{kSnow, 7};
                return Paint{kStonePale, f.v > cap - 1 ? 7 : (f.v < 1 ? 3 : 5)};
            }
            const double ex = f.p.x - (cx - hw - lip), ey = f.p.y - (cy - hd - lip_y);
            const double fw = 2 * (hw + lip), fd = 2 * (hd + lip_y);
            if (ex >= side + lip && ex < fw - side - lip && ey >= in && ey < fd - in) return Paint{kJoint, ey < in + row ? 2 : 0};
            const bool rim = ey < row || ex < 1;
            if (snowy) return Paint{kSnow, rim ? 8 : 7};
            return Paint{kStonePale, rim ? 7 : (ex >= fw - 1 ? 5 : 6)};
        });
        tag(Part::chimney, 200 + static_cast<int>(c));
        if (c == 0) {
            flue_x = cx;
            flue_y = V.row(V3{cx, cy, top});
        }
    }
    // ---- dormers: walls under a gable of their own that runs back into the slope, a window in front, a cap (its sill
    // with the dress of the fronts)
    std::vector<Vol> dvols(P.dormers.size());
    std::vector<RoofSkin> dskins(P.dormers.size());
    std::vector<Flat> dfronts(P.dormers.size());
    for (std::size_t i = 0; i < P.dormers.size(); ++i) {
        const Plan::Dormer& d = P.dormers[i];
        const Vol& m = P.volumes[static_cast<std::size_t>(d.volume)];
        Vol& dv = dvols[i];
        dv.role = Plan::annex, dv.top = Plan::gable_y;
        dv.x0 = d.x0, dv.x1 = d.x1, dv.y0 = d.y0, dv.y1 = d.y1, dv.zw = d.zw, dv.pitch = m.pitch, dv.over = m.over, dv.thick = m.thick;
        dv.roof = m.roof, dv.wall = m.wall == 0 || m.wall == 3 ? 3 : m.wall;
        dfronts[i] = draw_dormer_front(w, i, dv.wall);
        const double over = S.d(2), thick = S.d(2.5);
        skin_for(dskins[i], dv, 32 + static_cast<int>(i), roofings[static_cast<std::size_t>(d.volume)], over, thick);
        const Roof r = roof_of(dv, over, thick);
        const Flat& front = dfronts[i];
        const uint8_t stuff = wall_stuff(dv.wall);
        add_walls(so, r, d.foot * T - S.d(3), [&front, stuff](const Surf& f) -> Paint {
            if (f.face == Face::south) {
                const Ink k = front.get(f.sx, f.sy);
                if (k.ramp != kAir) return Paint{k.ramp, k.tone};
            }
            return Paint{stuff, 4};
        });
        tag(Part::dormer, 100 + static_cast<int>(i));
        add_roof(so, r, std::cref(dskins[i]));
        tag(Part::roof, 100 + static_cast<int>(i));
        caps_of(r, 100 + static_cast<int>(i));
    }
    // ---- gutters along the eaves of the south slopes (of the main block, and of an annex under a gable of its own),
    // hung under the edge of the roofing; downpipes from the main gutter down the corners of the main front
    if (P.gutters) {
        const double gr = S.pick(1.0, 1.25, 1.5), pr = S.pick(0.75, 1.0, 1.25);
        const auto metal = [&w](const Surf& f) -> Paint {
            if (w.snowy && f.n.z > 0.5) return Paint{kSnow, 7};
            const int tone = f.band >= 7 ? 6 : (f.band >= 6 ? 5 : (f.band >= 4 ? 4 : 3));
            return Paint{kIron, tone};
        };
        double zg = 0, yg = 0;
        for (std::size_t k = 0; k < P.volumes.size(); ++k) {
            const Vol& v = P.volumes[k];
            if (!(v.role == Plan::main || (v.role == Plan::annex && v.top == Plan::gable_x)) || !(v.top == Plan::gable_x || v.top == Plan::hip) || v.roof == 3) continue;
            const Roof r = roof_of(v, K.over * T, K.thick * T);
            const double X0 = r.x0 - r.over, X1 = r.x1 + r.over, Y1 = r.y1 + r.over, z = r.eaves() - r.thick + gr * 0.5;
            so.lying(V3{X0 + 0.5, Y1 + gr, z}, V3{X1 - 0.5, Y1 + gr, z}, gr, metal);
            tag(Part::gutter, static_cast<int>(k));
            if (k == 0) zg = z, yg = Y1 + gr;
        }
        const Vol& m = P.volumes[0];
        for (const int side : {1, 2}) {
            if (!(P.downpipes & side)) continue;
            const double x = side == 1 ? m.x0 * T + pr + S.d(2) : m.x1 * T - pr - S.d(2), y = m.y1 * T + pr + 0.25, bend = zg - gr - S.d(6);
            so.rod(V3{x, yg, zg - gr * 0.5}, V3{x, y, bend}, pr, metal);
            so.cylinder(V3{x, y, 0}, pr, bend, [&metal, &S](const Surf& f) -> Paint {
                // (the clips that hold it to the wall)
                if (floor_mod(static_cast<int>(std::floor(f.v)), S.px(24)) == S.px(12)) return Paint{kIron, 2};
                return metal(f);
            });
            tag(Part::pipe, 0);
        }
    }
    // ---- what stands out of the fronts (dress_of): a sill under every window, of stone (on stone and brick) or of
    // timber (on timber and boards; a dormer's of timber on boards), its top at the foot of the hole; a string course at
    // the floor of the upper storey (stone, brick); a plinth of stone under timber and boards, broken by the door; one
    // step or two before the door, of stone or timber; over it a hood on two brackets, or a small canopy
    {
        const HouseDress dress = dress_of(S, P);
        const auto stuff_of = [&](int volume) {
            const int wall = volume >= 100 ? dvols[static_cast<std::size_t>(volume - 100)].wall : P.volumes[static_cast<std::size_t>(volume)].wall;
            return wall == 1 || wall == 2 ? static_cast<uint8_t>(kStonePale) : static_cast<uint8_t>(kBeam);
        };
        const auto plain = [&snowed](uint8_t stuff) {
            return [stuff, &snowed](const Surf& f) -> Paint {
                if (f.face == Face::top) return snowed(f) ? Paint{kSnow, 7} : Paint{stuff, 7};
                return Paint{stuff, f.v < 1.0 ? 3 : 5};
            };
        };
        const int stones = S.px(13);
        const auto stone_skin = [&snowed, stones](uint64_t seed) {
            return [&snowed, stones, seed](const Surf& f) -> Paint {
                if (f.face == Face::top) return snowed(f) ? Paint{kSnow, 7} : Paint{kStonePale, 7};
                const int u = static_cast<int>(std::floor(f.u)) + static_cast<int>(seed % 7);
                if (floor_mod(u, stones) == stones - 1) return Paint{kJoint, 3};
                return Paint{kStonePale, (f.v < 1.0 ? 3 : 5) - static_cast<int>(hash3(seed, floor_div(u, stones), 1) % 2)};
            };
        };
        const bool wood = P.timber_steps;
        const auto step_skin = [&snowed, wood](const Surf& f) -> Paint {
            if (f.face == Face::top) {
                if (snowed(f)) return Paint{kSnow, 7};
                return wood ? Paint{kBeam, 6} : Paint{kStonePale, 7};
            }
            if (wood) return Paint{kBeam, f.v > 1 ? 4 : 2};
            return Paint{kStonePale, f.v > 1 ? 4 : 3};
        };
        const auto put = [&](const HouseBox& b, const Skin& skin) { so.box(V3{b.x0, b.y0, b.z0}, V3{b.x1, b.y1, b.z1}, skin); };
        for (const HouseBox& b : dress.sills) put(b, plain(stuff_of(b.volume)));
        for (const HouseBox& b : dress.courses) put(b, stone_skin(hash3(s.seed, b.volume, 0xc0)));
        for (const HouseBox& b : dress.plinths) put(b, stone_skin(hash3(s.seed, b.volume, 0x91)));
        for (const HouseBox& b : dress.steps) put(b, step_skin);
        for (const HouseBox& b : dress.hoods) put(b, plain(stuff_of(b.volume)));
        for (const HouseBox& b : dress.brackets) put(b, plain(stuff_of(b.volume)));
        if (dress.canopy) {
            const HouseBox& c = dress.canopy_slab;
            Roof r;
            r.kind = Roof::lean_s;
            r.over = S.d(1), r.thick = S.d(2);
            r.x0 = c.x0, r.x1 = c.x1, r.y0 = c.y0, r.y1 = c.y1 - r.over;
            r.pitch = (c.z1 - c.z0) / (c.y1 - c.y0);
            r.zw = c.z1;  // (where its underside meets the wall)
            const int roof = P.volumes[0].roof;
            add_roof(so, r, [&w, roof](const Surf& f) -> Paint {
                if (f.face == Face::south) return Paint{roof == 3 ? kThatchDark : kBeam, f.v > 1.0 ? 5 : 2};
                if (w.snowy) return Paint{kSnow, 7};
                const int course = static_cast<int>(std::floor(f.v / 3.0));
                return Paint{roof_main(roof), (static_cast<int>(std::floor(f.v)) % 3 == 0 ? 3 : 5) + (course % 2)};
            });
        }
        tag(Part::dress, 0);
    }
    // ---- where roofs meet, lead: in the valleys where one roof runs into another, round the foot of a chimney, where a
    // roof runs against the walls of another volume (a dormer's front, a tower, a wall it runs into). Two pixels side by
    // side, of two such parts, whose points lie within `near` of each other, are where they meet.
    {
        const double near = 2.25;
        const int M = p.M;
        std::vector<std::pair<int, int>> lead;
        const auto slope = [&](int own, int face) { return of[static_cast<std::size_t>(own)].part == Part::roof && (face == static_cast<int>(Face::roof) || face == static_cast<int>(Face::side)); };
        for (int y = -M; y < p.c.h - M; ++y)
            for (int x = -M; x < p.c.w - M; ++x) {
                const int own = so.owner(x, y);
                if (own < 0) continue;
                const Of& a = of[static_cast<std::size_t>(own)];
                const bool on_slope = slope(own, so.face(x, y));
                const bool upstand = (a.part == Part::chimney || a.part == Part::dormer) && so.face(x, y) == static_cast<int>(Face::south);
                if (!on_slope && !upstand) continue;
                // (on tiles of 16 the lead of a valley is a pixel wide: on the part that runs into the main roof only)
                if (S.small() && on_slope && a.volume == 0) continue;
                bool meets = false;
                const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
                for (int n = 0; n < 4 && !meets; ++n) {
                    const int other = so.owner(nx[n], ny[n]);
                    if (other < 0 || other == own) continue;
                    const Of& b = of[static_cast<std::size_t>(other)];
                    if (b.volume == a.volume) continue;
                    const bool b_slope = slope(other, so.face(nx[n], ny[n]));
                    const bool pair = on_slope ? b_slope || b.part == Part::chimney || b.part == Part::dormer || b.part == Part::wall : b_slope;
                    if (!pair) continue;
                    const V3 pa = so.point(x, y), pb = so.point(nx[n], ny[n]);
                    const double dx = pa.x - pb.x, dy = pa.y - pb.y, dz = pa.z - pb.z;
                    meets = dx * dx + dy * dy + dz * dz <= near * near;
                }
                if (meets) lead.push_back({x, y});
            }
        for (const auto& [x, y] : lead) p.put(x, y, kTin, (so.face(x, y) == static_cast<int>(Face::south) ? 4 : 5) - (S.small() ? 1 : 0));
    }
    // ---- light and shadow: what one part keeps from the light on another, the light of the fronts on what faces it
    // (the fronts, and what stands out of them), an outline against the ground, the shadow
    const int n = so.count();
    so.shade(0, n, [&](int shape, int) {
        const Part q = of[static_cast<std::size_t>(shape)].part;
        return q != Part::dress && q != Part::gutter && q != Part::pipe;
    });
    if (front_shade) so.shade_front(0, n, [&](int shape, int face) {
        const Part q = of[static_cast<std::size_t>(shape)].part;
        if (q == Part::dress || q == Part::gutter || q == Part::pipe) return true;
        return face == static_cast<int>(Face::south) && (q == Part::wall || q == Part::dormer || q == Part::chimney);
    });
    so.outline(0, n);
    so.shadow(0, n, kThingShade, kThingShade2);
    if (s.smoke == 1 && !P.chimneys.empty()) smoke(S, p, static_cast<int>(std::lround(flue_x)), static_cast<int>(std::lround(flue_y)), frame);
}

// ============================================================ the kind ==

// Whether a settled house is laid out as it was settled: its plan, with as many additions.
bool as_settled(const Building& s) {
    const Plan P = plan_house(s);
    return P.plan == s.plan && static_cast<int>(P.parts.size()) == s.adds && !P.fronts.empty();
}

// The choices of a house, settled in a fixed order: the storeys, the shape of its main roof, its wall, its roof, its
// paint, its smoke, its plan, how many more parts. What the map gives is kept; what it leaves the seed makes, so that it
// fits with what the map gives (a house too low for two storeys of the plan it asks for has one).
// (The weights of its architecture are leanings: what fits its rectangle goes before them, so that a house left to its
// seed fits wherever any house does.)
void settle_house(Building& s, FeatureRng& rng) {
    const ArchitectureRecord& A = architecture_record(s.architecture);
    const double r_storeys = rng.uniform(), r_shape = rng.uniform();
    const double r_wall = rng.uniform();
    const double r_roof = rng.uniform();
    const int paint = rng.below(4);
    const bool smoke = rng.chance(A.chimney.smoke);
    const double r_plan = rng.uniform(), r_adds = rng.uniform();
    const Building asked = s;
    const int need = std::max(s.adds, 0);
    const auto room = [&](int storeys, int shape, int plan) { return best_room(s.architecture, s.w, s.h, storeys, shape, plan); };
    // (`sure`: one storey only where its room was counted: see below)
    const auto settle = [&](bool sure) {
        s = asked;
        if (s.storeys < 0) {
            // two storeys: more often in a high rectangle; and by the architecture's weights (even weights: as often as that;
            // toward two alone: always, where they fit)
            const double high = s.h >= 8 ? 0.5 : (s.h >= 7 ? 0.4 : (s.h >= 6 ? 0.25 : 0.1));
            const double lean = A.weight.storeys[1] / (A.weight.storeys[0] + A.weight.storeys[1]);
            const double two = lean <= 0.5 ? high * (lean * 2) : high + (1 - high) * (lean - 0.5) * 2;
            s.storeys = r_storeys < two && room(2, s.shape, s.plan) >= need ? 1 : 0;
            if (sure && s.storeys == 0 && room(1, s.shape, s.plan) < need && room(2, s.shape, s.plan) >= need) s.storeys = 1;
        }
        const int storeys = s.storeys + 1;
        if (s.shape < 0) {
            s.shape = pick_of(A.weight.shape, r_shape);
            if (room(storeys, s.shape, s.plan) < need) {
                // one that fits: a gable along the front or a hip, if the architecture has them; else any
                int shape = -1;
                for (int k = 0; k < 2 && shape < 0; ++k)
                    if (A.weight.shape[static_cast<std::size_t>(k)] > 0 && room(storeys, k, s.plan) >= need) shape = k;
                for (int k = 0; k < 3 && shape < 0; ++k)
                    if (room(storeys, k, s.plan) >= need) shape = k;
                s.shape = std::max(shape, 0);
            }
        }
        if (s.wall < 0) s.wall = pick_of(A.weight.wall, r_wall);
        if (s.roof < 0) s.roof = pick_of(A.weight.roof, r_roof);
        if (s.paint < 0) s.paint = paint;
        if (s.smoke < 0) s.smoke = smoke ? 1 : 0;
        if (s.plan < 0) {
            // a plan that fits, by weights: block, L, T, U, tower (a tower stands well only by a house of some width)
            const double narrow = s.w >= 6 ? 1.0 : (s.w == 5 ? 0.5 : 0.25);
            double weight[5] = {A.weight.plan[0], A.weight.plan[1], A.weight.plan[2], A.weight.plan[3], A.weight.plan[4] * narrow};
            double total = 0;
            bool fits[5];
            for (int k = 0; k < 5; ++k) {
                fits[k] = room_for(s.architecture, s.w, s.h, storeys, s.shape, k) >= need;
                total += fits[k] ? weight[k] : 0;
            }
            if (!(total > 0)) {
                // (none of the plans the architecture leans toward fits: any plan that does)
                total = 0;
                for (int k = 0; k < 5; ++k) weight[k] = 1, total += fits[k] ? 1 : 0;
            }
            s.plan = 0;
            double at = r_plan * total;
            for (int k = 0; k < 5; ++k) {
                if (!fits[k] || !(weight[k] > 0)) continue;
                s.plan = k;
                if (at < weight[k]) break;
                at -= weight[k];
            }
        }
        if (s.adds < 0) {
            const int most = std::max(0, room_for(s.architecture, s.w, s.h, storeys, s.shape, s.plan));
            const int want = pick_of(A.weight.adds, r_adds);
            s.adds = std::min(want, most);
        }
    };
    // A house whose storeys the seed chooses has one storey wherever it has not two, without a count of the room that one
    // storey leaves for the additions a map asks for. In the classic architecture a house so settled is laid out as it
    // was settled all the same. In another it may not be (a tower may need the height of two storeys, an addition their
    // room): then it is settled anew with one storey only where the room was counted, and what check_building passes is
    // laid out as it is settled in every architecture.
    settle(false);
    if (!as_settled(s)) settle(true);
}

const char* const kPlanNames[5] = {"block", "ell", "tee", "you", "tower"};

// (Counted in tiles: the same at every size.)
std::string refuse_house(const Scale&, const Building& b) {
    const int storeys = b.storeys < 0 ? -1 : b.storeys + 1;
    const int need = std::max(b.adds, 0);
    const auto best_room = [&](int w, int h, int st, int shape, int plan) { return building_detail::best_room(b.architecture, w, h, st, shape, plan); };
    if (best_room(b.w, b.h, storeys, b.shape, b.plan) >= need) return "";
    // what it asks for: the plan, two storeys, its gable to the front, more parts (and in which architecture, if not the
    // classic one: its proportions make the sizes)
    std::string what = "a house " + std::to_string(b.w) + " x " + std::to_string(b.h);
    if (b.architecture != 0) what += " in the architecture '" + architecture_record(b.architecture).name + "'";
    if (b.plan >= 0) what += std::string(" of plan ") + kPlanNames[b.plan];
    std::string more;
    if (storeys == 2) more += ", of two storeys";
    if (b.shape == 2) more += ", its gable to the front";
    if (b.adds > 0) more += ", with " + std::to_string(b.adds) + (b.adds == 1 ? " more part" : " more parts");
    if (!more.empty()) what += more + ",";
    // the height it needs at its width, the width at its height, or both
    const BuildingKind& kind = house_kind().info;
    for (int h = b.h + 1; h <= kind.max_h; ++h)
        if (best_room(b.w, h, storeys, b.shape, b.plan) >= need) {
            if (b.shape == 2 && storeys != 2 && b.plan < 0 && b.adds <= 0)
                return "a house " + std::to_string(b.w) + " tiles wide" + (b.architecture != 0 ? " in the architecture '" + architecture_record(b.architecture).name + "'" : std::string()) +
                       " needs " + std::to_string(h) + " tiles of height at least for its gable to face the front and its roof to run back from it, and this one has " +
                       std::to_string(b.h);
            return what + " needs " + std::to_string(h) + " tiles of height at least, and this one has " + std::to_string(b.h);
        }
    for (int w = b.w + 1; w <= kind.max_w; ++w)
        if (best_room(w, b.h, storeys, b.shape, b.plan) >= need)
            return what + " needs " + std::to_string(w) + " tiles of width at least, and this one has " + std::to_string(b.w);
    for (int grow = 2; grow <= kind.max_w + kind.max_h; ++grow)
        for (int w = b.w + 1; w <= std::min(kind.max_w, b.w + grow - 1); ++w) {
            const int h = b.h + grow - (w - b.w);
            if (h <= kind.max_h && best_room(w, h, storeys, b.shape, b.plan) >= need)
                return what + " needs " + std::to_string(w) + " x " + std::to_string(h) + " tiles at least, and this one has " + std::to_string(b.w) + " x " +
                       std::to_string(b.h);
        }
    const int most = best_room(kind.max_w, kind.max_h, storeys, b.shape, b.plan);
    if (b.adds > 0 && most >= 0)
        return what + ": a house like it has room for " + std::to_string(most) + " more part" + (most == 1 ? "" : "s") + " at most, in any rectangle";
    return what + " needs more room than a house may have (" + std::to_string(kind.max_w) + " x " + std::to_string(kind.max_h) + " tiles)";
}

void draw_house_part(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part != 1) draw_house(S, p, s, tint, weather, frame);
}

std::vector<BuildingOpening> house_openings(const Scale& S, const Building& s) {
    const Plan P = plan_house(s);
    std::vector<BuildingOpening> out;
    // the door first, then the windows of each front
    std::vector<int> order;
    if (!P.fronts.empty()) order.push_back(P.fronts[0].volume);
    for (std::size_t k = 0; k < P.volumes.size(); ++k)
        if (std::find(order.begin(), order.end(), static_cast<int>(k)) == order.end()) order.push_back(static_cast<int>(k));
    for (const int k : order)
        for (const Opening& o : openings_of(S, P, k, false)) out.push_back({o.door, o.cx - o.half, o.top, o.cx + o.half, o.bottom});
    for (std::size_t i = 0; i < P.dormers.size(); ++i) {
        const Opening o = dormer_window(S, P, i, false);
        out.push_back({false, o.cx - o.half, o.top, o.cx + o.half, o.bottom});
    }
    return out;
}

std::vector<Box> house_ground(const Scale&, const Building& b) { return {{0, 0, b.w, b.h}}; }

bool house_moves(const Building& b) { return b.smoke == 1; }

}  // namespace

HouseDress house_dress(const Scale& S, const Building& s) { return dress_of(S, plan_house(s)); }

std::vector<HouseDetail> house_details_of(const Scale& S, const Building& s) {
    const Plan P = plan_house(s);
    const Nums& K = nums_of(P.architecture);
    const double T = S.T;
    const Projection V = standing_view(P.h * T);
    std::vector<HouseDetail> out;
    const auto add = [&](const char* name, double x, double row) { out.push_back({name, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(row))}); };
    const auto open = house_openings(S, s);
    if (!open.empty()) add("door", (open[0].x0 + open[0].x1) / 2.0, (open[0].y0 + open[0].y1) / 2.0);
    for (const Opening& o : openings_of(S, P, 0, false))
        if (!o.door) {
            add("window", o.cx, (o.top + o.bottom) / 2.0);
            break;
        }
    if (!P.dormers.empty()) {
        const Opening o = dormer_window(S, P, 0, false);
        add("dormer", o.cx, o.top);
    }
    if (!P.chimneys.empty()) add("chimney", P.chimneys[0].x * T, V.row(V3{0, P.chimneys[0].y * T, P.chimneys[0].top * T}));
    const Vol& m = P.volumes[0];
    if (m.top == Plan::gable_x || m.top == Plan::hip) add("ridge", (m.x0 + m.x1) / 2 * T, V.row(V3{0, (m.y0 + m.y1) / 2 * T, ridge_z(m) * T}));
    else if (m.top == Plan::gable_y) add("ridge", (m.x0 + m.x1) / 2 * T, V.row(V3{0, (m.y0 + m.y1) / 2 * T, ridge_z(m) * T}));
    for (const Vol& v : P.volumes)
        if (v.role == Plan::wing && (m.top == Plan::gable_x || m.top == Plan::hip)) {
            // half way up the valley where the wing's slope meets the main roof's south slope, on the side of the wing where
            // more of the main roof lies
            const double ze_m = eaves_z(m), ze_w = eaves_z(v), zr_w = ridge_z(v), z = (std::max(ze_m, ze_w) + zr_w) / 2;
            const double run = (z - ze_w) / v.pitch, x = v.x0 - m.x0 > m.x1 - v.x1 ? v.x0 - K.over + run : v.x1 + K.over - run;
            const double y = m.y1 + K.over - (z - ze_m) / m.pitch;
            add("valley", x * T, V.row(V3{0, y * T, z * T}));
            break;
        }
    if (P.gutters) add("gutter", (m.x0 + m.x1) / 2 * T, V.row(V3{0, (m.y1 + K.over) * T, eaves_z(m) * T}));
    return out;
}

void draw_house_checked(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade) {
    draw_house(S, p, s, tint, weather, frame, front_shade);
}

const Kind& house_kind() {
    static const Kind kind = {
        {"house", 3, 4, 12, 10, "a house of a few volumes on a plan grown from its seed: a main block, wings, a tower, an annex, a porch"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"timber", "stone", "brick", "boards"}},
            {"roof", {"shakes", "slate", "pantiles", "thatch"}},
            {"shape", {"gable", "hip", "facing"}},
            {"paint", {"green", "blue", "red", "ochre"}},
            {"smoke", {"no", "yes"}},
            {"plan", {"block", "ell", "tee", "you", "tower"}},
            {"adds", {"0", "1", "2", "3"}},
        },
        settle_house,
        refuse_house,
        draw_house_part,
        false,
        house_openings,
        house_ground,
        house_moves,
    };
    return kind;
}

}  // namespace spritegen::tiles::building_detail
