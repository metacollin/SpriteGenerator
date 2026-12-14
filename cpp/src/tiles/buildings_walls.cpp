// Tile generator: a town wall, a rampart round a court (see buildings.hpp),
// built of volumes on a plan and drawn as solids in the view of what stands.
//
// The plan (plan_rampart), in metres as a house's: walls two metres thick
// round a court, three or four metres high, each with a walk of flagstones
// on top and merlons along its outer edge; a tower at each corner (square
// under a pyramid, round under a cone, or open with battlements round its
// platform, as the choices say), towers between them on long walls (more
// often than not of another make than those at the corners), and in the middle
// of the south wall a gatehouse that stands out before it: a block with the
// gateway under an arch through it, battlements or a roof on top, or a lower
// block between two round towers. The south wall stands a little behind the
// front edge of the rectangle, so that its towers and its gatehouse stand out
// before it. The north wall is set as far up as lets its towers stand inside
// the picture (their tops a little above the rectangle at the most): the
// court is what lies between the walls, and is left to the map: its ground
// shows, and houses may stand in it. Seen from the south and above, the north
// wall shows its walk and the face it turns to the court, its merlons along
// its far edge; the side walls their walks; the south wall its walk and its
// outer face. The far side (the north wall, the side walls and their towers)
// is drawn behind everything that stands in the court, the near side (the
// south wall, its towers and the gatehouse) in its turn.
//
// Faces are of dressed stone in courses of blocks, or of brick; a string
// course of stone runs under the walks, a batter of stone stands out at the
// foot of the outer face, square towers of brick have quoins of stone.
// Towers have arrow slits on their axes, one to a storey, or in a row of three
// on a broad face. The damp greens the feet of the faces with the years; old
// walls have lost merlons. A gatehouse that is a block carries two banners in
// the paint of the rampart, mirror images of each other about the gate, as the
// whole rampart is.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles::building_detail {

namespace {

using Plan = RampartPlan;
using Tower = RampartPlan::Tower;

// How far the south wall stands behind the front edge; how deep a merlon is; the reach of the eaves of the roofs of towers
// and their thickness; twin towers by the gate (their radius).
const double kSouthBack = 0.5, kMerlonD = 0.375, kTowerOver = 0.0625, kTowerThick = 3.0 / 32, kTwinR = 0.875;

// The numbers of a rampart's architecture (see architecture.hpp), as the plan and the drawing use them. In the classic
// architecture each is what it was when it was a constant here.
struct Nums {
    // The walls: how thick, how high (one storey, two).
    double thick, one, two;
    // Merlons: how wide, how high, a step from one to the next.
    double merlon_w, merlon_h, merlon_step;
    // Towers: at the corners (half their width, how far they rise above the walls), between them (three eighths
    // narrower, half a metre lower); the pitch of their roofs.
    double corner_half, corner_up, tower_half, tower_up, tower_pitch;
    // The gatehouse: the gateway (its width, the height of the top of its arch), the block (three metres wider than the
    // gateway; between twin towers a metre and a half), how far it rises above the walls; the pitch of its roof (that of
    // the roofs of houses).
    double gate_w, gate_h, gate_block, twin_block, gate_up, gate_pitch;
    explicit Nums(int architecture) {
        const ArchitectureRecord& a = architecture_record(architecture);
        const ArchitectureRecord::Rampart& r = a.rampart;
        thick = r.thick, one = r.height, two = r.tall;
        merlon_w = r.merlon_w, merlon_h = r.merlon_h, merlon_step = r.step;
        corner_half = r.tower, corner_up = r.rise, tower_half = r.tower - 0.375, tower_up = r.rise - 0.5, tower_pitch = r.pitch;
        gate_w = r.gate_w, gate_h = r.gate_h, gate_block = r.gate_w + 3, twin_block = r.gate_w + 1.5, gate_up = r.above, gate_pitch = a.house.pitch;
    }
};
// How far above the rectangle the far side may rise (in tiles of the screen): the tops of the towers behind.
const double kAbove = 1.5;
// How far a shadow may fall beyond the rectangle (building_reach, in tiles: metres across), less its fringe.
const double kShadowRoom = kBuildingReach / 32.0 - 0.125;
// A wall longer than this between its corner towers has towers between them.
const double kLongWall = 9.0;

int cell(double v) { return static_cast<int>(std::floor(v)); }

// The top of a tower: its battlements' merlons, or the point of its roof.
double tower_top(const Nums& K, const Tower& t) {
    if (!t.roofed) return t.zw + K.merlon_h;
    return t.zw + kTowerThick + t.pitch * (t.half + kTowerOver);
}

// What the choices and the seed make of a rampart (but where its north wall stands).
struct Spec {
    int architecture = 0;
    int w = 20, h = 18, storeys = 1, roof = 0, shape = 0;
    bool twin = false, gate_roofed = false, wall_round = false, wall_roofed = false;
};

// Lays a rampart out; how many rows of the court's ground show on the screen, in tiles.
double lay_out(const Spec& s, Plan& P) {
    P = Plan{};
    P.w = s.w, P.h = s.h;
    P.architecture = s.architecture;
    const Nums K(s.architecture);
    const double W = s.w, H = s.h;
    const Projection V = standing_view(H);
    P.t = K.thick;
    P.zw = s.storeys >= 2 ? K.two : K.one;
    const double so = H - kSouthBack;  // the south wall's outer face
    P.ys = so - P.t;
    // ---- the gatehouse, in the middle of the south wall, standing out before it to the front edge
    Plan::Gate& g = P.gate;
    g.twin = s.twin, g.roofed = s.gate_roofed && !s.twin;
    const double gw = g.twin ? K.twin_block : K.gate_block;
    g.x0 = W / 2 - gw / 2, g.x1 = W / 2 + gw / 2, g.y1 = H, g.y0 = P.ys - (g.twin ? 0.0 : 0.5);
    g.zw = P.zw + (g.twin ? K.gate_up - 0.5 : K.gate_up);
    g.arch_w = K.gate_w, g.arch_h = K.gate_h;
    const bool round = s.shape == 1, roofed = s.roof == 1;
    const auto tower = [&](Tower::Role role, double x, double y, double half, double up, bool rnd, bool rf, int part) {
        Tower t;
        t.role = role, t.x = x, t.y = y, t.half = half, t.zw = P.zw + up, t.round = rnd, t.roofed = rf, t.part = part;
        t.pitch = K.tower_pitch;
        P.towers.push_back(t);
    };
    // (the shadow of a tower whose east side is at x: how far east it reaches, by the light of the view, its merlons or the
    // eaves of its roof and its point)
    const double east = -V.to_light().x;
    const auto reach_under = [&](double x_east, double half, double zt, bool rf, double pitch) {
        if (!rf) return x_east + east * (zt + K.merlon_h);
        // (the rim of its eaves, as high as the top of a pyramid's; the point, with its finial)
        return std::max(x_east + kTowerOver + east * (zt + kTowerThick), x_east - half + east * (zt + kTowerThick + pitch * (half + kTowerOver) + 0.25));
    };
    const auto reach_of = [&](double x_east, double half, double zt, bool rf) { return reach_under(x_east, half, zt, rf, K.tower_pitch); };
    // the corner towers stand on the corners, or as far in from them (mirrored, east and west) as lets their shadow fall
    // inside the reach
    double inset = 0;
    while (inset < 1.0 && reach_of(W - inset, K.corner_half, P.zw + K.corner_up, roofed) > W + kShadowRoom + 1e-9) inset += 0.125;
    const double cx0 = K.corner_half + inset, cx1 = W - K.corner_half - inset, span_x = cx1 - cx0 - 2 * K.corner_half;
    const int north_towers = span_x > kLongWall ? (span_x > 2 * kLongWall ? 2 : 1) : 0;
    // ---- the north wall: as far up as lets the tops of its towers (at its corners and between them) stand kAbove above
    // the rectangle at the most, its merlons inside it
    const auto north_ok = [&](double yn) {
        std::vector<Tower> tops;
        Tower c;
        c.pitch = K.tower_pitch;
        c.y = yn + P.t / 2, c.half = K.corner_half, c.zw = P.zw + K.corner_up, c.round = round, c.roofed = roofed;
        tops.push_back(c);
        if (north_towers > 0) {
            Tower m = c;
            m.half = K.tower_half, m.zw = P.zw + K.tower_up, m.round = s.wall_round, m.roofed = s.wall_roofed;
            tops.push_back(m);
        }
        for (const Tower& t : tops) {
            const double back = t.roofed ? t.y : t.y - t.half;  // (a roof's point is over its middle; battlements stand on its back edge)
            if (V.row(V3{0, back, tower_top(K, t)}) < -kAbove - 1e-9) return false;
        }
        return V.row(V3{0, yn, P.zw + K.merlon_h}) >= -1e-9;
    };
    double yn = -H;
    while (yn < H && !north_ok(yn)) yn += 0.125;
    P.yn = yn;
    // ---- the towers at the corners, and between them on long walls (within the side walls' thickness, so that they stand
    // clear of the court), of the seed's make
    const double ycn = yn + P.t / 2, ycs = P.ys + P.t / 2;
    tower(Tower::corner, cx0, ycn, K.corner_half, K.corner_up, round, roofed, 1);
    tower(Tower::corner, cx1, ycn, K.corner_half, K.corner_up, round, roofed, 1);
    const double span_y = ycs - ycn - 2 * K.corner_half;
    for (int k = 1; k <= north_towers; ++k) {
        // (those of the west half spaced along the wall, those of the east half their mirror images about the gate)
        const int j = std::min(k, north_towers + 1 - k);
        const double x = std::round((cx0 + (cx1 - cx0) * j / (north_towers + 1)) * 8) / 8;
        tower(Tower::wall, 2 * k <= north_towers + 1 ? x : W - x, ycn, K.tower_half, K.tower_up, s.wall_round, s.wall_roofed, 1);
    }
    if (span_y > kLongWall) {
        // (on the side walls, as high as lets the shadow of the east one fall inside the reach)
        double up = K.tower_up;
        while (up > 0.25 && reach_of(W - P.t / 2 + K.tower_half, K.tower_half, P.zw + up, s.wall_roofed) > W + kShadowRoom + 1e-9) up -= 0.125;
        for (const double x : {P.t / 2, W - P.t / 2}) tower(Tower::wall, x, std::round((ycn + ycs) / 2 * 8) / 8, K.tower_half, up, s.wall_round, s.wall_roofed, 1);
    }
    tower(Tower::corner, cx0, ycs, K.corner_half, K.corner_up, round, roofed, 2);
    tower(Tower::corner, cx1, ycs, K.corner_half, K.corner_up, round, roofed, 2);
    if (g.twin)
        for (const double side : {-1.0, 1.0}) tower(Tower::gate, W / 2 + side * (gw / 2 + kTwinR * 0.5), H - kTwinR, kTwinR, K.gate_up + 0.25, true, roofed, 2);
    // ---- every tower's shadow inside the reach, to the east and to the south. The towers at the corners stand in from
    // them and those on the side walls stand lower, as far as that goes (above). In an architecture of higher walls,
    // higher towers or steeper roofs than that keeps in the reach, the towers of a kind (at the corners; on the north
    // wall; on the side walls; by the gate: mirror images, so alike) have roofs less steep, until their points cast
    // their shadows inside it, and then stand less high above the walls. (No rampart of the classic architecture
    // comes to this.)
    {
        const double east_edge = W + kShadowRoom + 1e-9, south_edge = V.row(V3{0, H, 0}) + kShadowRoom + 1e-9;
        const auto row = [&](double y, double z) { return V.row(V.shadow(V3{0, y, z})); };
        // (0: in the reach; 1: the point of its roof is out of it; 2: its top or its eaves)
        const auto out = [&](const Tower& t) {
            if (reach_under(t.x + t.half, t.half, t.zw, false, 0) > east_edge && !t.roofed) return 2;
            if (!t.roofed) return row(t.y + t.half, t.zw + K.merlon_h) > south_edge ? 2 : 0;
            if (t.x + t.half + kTowerOver + east * (t.zw + kTowerThick) > east_edge || row(t.y + t.half + kTowerOver, t.zw + kTowerThick) > south_edge) return 2;
            const double point = t.zw + kTowerThick + t.pitch * (t.half + kTowerOver) + 0.25;
            return t.x + east * point > east_edge || row(t.y, point) > south_edge ? 1 : 0;
        };
        const auto kind_of = [&](const Tower& t) { return t.role == Tower::corner ? 0 : (t.role == Tower::gate ? 3 : (t.y == ycn ? 1 : 2)); };
        for (int kind = 0; kind < 4; ++kind)
            for (int guard = 0; guard < 256; ++guard) {
                int worst = 0;
                for (const Tower& t : P.towers)
                    if (kind_of(t) == kind) worst = std::max(worst, out(t));
                if (worst == 0) break;
                bool changed = false;
                for (Tower& t : P.towers) {
                    if (kind_of(t) != kind) continue;
                    if (worst == 1 && t.pitch > 0.25 + 1e-9) t.pitch = std::max(0.25, t.pitch - 0.125), changed = true;
                    else if (t.zw > P.zw + 0.25 + 1e-9) t.zw = std::max(P.zw + 0.25, t.zw - 0.125), changed = true;
                }
                if (!changed) break;
            }
    }
    // ---- the court: the rows of ground that show between the foot of the north wall's inner face and the back edge of
    // the south wall's walk
    return V.row(V3{0, P.ys, P.zw}) - V.row(V3{0, yn + P.t, 0});
}

Spec spec_of(const Building& b) {
    FeatureRng rng(b.seed, salt("rampart_plan"));
    Spec s;
    s.architecture = b.architecture;
    s.w = b.w, s.h = b.h;
    s.storeys = b.storeys == 1 ? 2 : 1;
    s.roof = std::clamp(b.roof, 0, 1);
    s.shape = std::clamp(b.shape, 0, 1);
    s.twin = rng.chance(0.5);
    s.gate_roofed = rng.chance(0.5);
    // the towers between the corners: of another make than those at the corners, more often than not
    s.wall_round = rng.chance(0.65) ? s.shape == 0 : s.shape == 1;
    s.wall_roofed = rng.chance(0.5);
    return s;
}

}  // namespace

RampartPlan plan_rampart(const Building& b) {
    Plan P;
    lay_out(spec_of(b), P);
    return P;
}

namespace {

// ============================================================ drawing ==

struct World {
    const Scale& S;
    const Building& b;
    const Plan& P;
    Projection V;
    int weather = 0;
    bool snowy = false, brick = false;
    TorusLayout L;
    Grid damp;
    World(const Scale& s, const Building& bb, const Plan& p, const Tint& tint, int w)
        : S(s), b(bb), P(p), V(standing_view(p.h * s.T)), weather(w), brick(bb.wall == 1), L(patches_of(bb)) {
        snowy = biome_of(tint).snow;
        damp = L.blobs(1, life_rule("B4678/S35678"), 0.45, 30);
    }
    bool at(const Grid& g, int x, int y) const { return patch_at(S, g, x, y) != 0; }
};

// A point of masonry on a face: (u, v) where it lies on the face (u along it, v up from its foot), in pixels; `light` a
// tone more or less. Stone in courses of blocks of 14 to 25 pixels (on tiles of 32), the joints of one course apart from
// those of the next; or brick in courses of four rows (three on smaller tiles). The damp greens its foot with the years.
Paint masonry(const World& w, const Surf& f, double u, double v, int light, uint64_t seed) {
    const Scale& S = w.S;
    const int x = f.sx, y = f.sy;
    if (w.weather > 0 && w.at(w.damp, x, y)) {
        const double low = S.d(w.weather == 1 ? 6 : 14);
        if (v < low) return Paint{kMoss, (x + y) % 5 == 0 ? 4 : (v > low - 1 ? 6 : 5)};
    }
    const int iu = cell(u) + 4096, iv = cell(v);
    if (w.brick) {
        const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10), bond = bl / 2;
        const int course = floor_div(iv, bc), lv = floor_mod(iv, bc), lu = floor_mod(iu + (course % 2) * bond, bl);
        if (lv == bc - 1 || lu == bl - 1) return Paint{kMortar, 4 + light};
        const uint64_t r = hash3(seed, course, floor_div(iu + (course % 2) * bond, bl));
        const uint8_t ramp = r % 9 == 0 ? static_cast<uint8_t>(kBrickBurnt) : (r % 9 == 1 ? static_cast<uint8_t>(kBrickOrange) : static_cast<uint8_t>(kBrick));
        return Paint{ramp, (lv == bc - 2 ? 6 : (lv == 0 ? 4 : 5)) + light - ((r >> 8) % 3 == 0 ? 1 : 0)};
    }
    const int sc = S.px(8), course = floor_div(iv, sc), lv = floor_mod(iv, sc);
    const int off = static_cast<int>(hash3(seed, course, 3) % static_cast<uint64_t>(S.px(16)));
    // the blocks of the course: lengths from the seed, laid from a start before the face
    const int period = S.px(14) * 64;
    const int base = floor_div(iu, period) * period;
    int start = base - off, block = floor_div(iu, period) * 64, len = 0;
    for (int guard = 0; guard < 256; ++guard) {
        len = S.px(14) + static_cast<int>(hash3(seed, course * 977 + block, 5) % static_cast<uint64_t>(S.px(12)));
        if (start + len > iu) break;
        start += len;
        ++block;
    }
    const int lu = iu - start;
    if (lv == 0 || lu == len - 1) return Paint{kJoint, 3 + light};
    const uint64_t r = hash3(seed, course * 977 + block, 9);
    const uint8_t ramp = r % 6 == 0 ? static_cast<uint8_t>(kStonePale) : (r % 6 == 1 ? static_cast<uint8_t>(kStoneWarm) : static_cast<uint8_t>(kStone));
    int tone = 5 + light + static_cast<int>((r >> 8) % 3) - 1;
    if (lv == sc - 1) tone += 1;  // the top of a block, in the light
    else if (lv == 1) tone -= 1;  // its foot
    if (lu == 0) tone += 1;       // its west side
    else if (lu == len - 2) tone -= 1;
    return Paint{ramp, tone};
}

// A point of a walk or a platform, seen from above: flagstones (of stone, also on a wall of brick); snow in a frost.
Paint walk(const World& w, const Surf& f, uint64_t seed) {
    const Scale& S = w.S;
    if (w.snowy) return Paint{kSnow, (f.sx * 3 + f.sy) % 11 == 0 ? 6 : 7};
    // flags a metre across and two thirds of a metre back (a third of a tile on the screen), in the light: paler than a
    // face, their joints faint, the edge of a flag toward the light catching it
    const int fr = S.px(21), fl = S.px(32);
    const int iy = cell(f.p.y) + 8192, row = floor_div(iy, fr), ly = floor_mod(iy, fr);
    const int off = static_cast<int>(hash3(seed, row, 17) % static_cast<uint64_t>(fl));
    const int col = floor_div(cell(f.p.x) + off + 8192, fl), lx = floor_mod(cell(f.p.x) + off + 8192, fl);
    const uint64_t r = hash3(seed, row * 1013 + col, 21);
    const uint8_t ramp = (r >> 4) % 5 == 0 ? static_cast<uint8_t>(kStone) : static_cast<uint8_t>(kStonePale);
    if (ly >= fr - 2 || lx == fl - 1) return Paint{ramp, 4};
    int tone = 6 + ((r & 3) == 0 ? -1 : 0);
    if (ly <= 1 || lx == 0) tone += 1;
    return Paint{ramp, tone};
}

// A merlon: dressed stone (brick on a wall of brick), its coping of stone lit on top.
Paint merlon(const World& w, const Surf& f, int light) {
    if (f.face == Face::top) return w.snowy ? Paint{kSnow, 7} : Paint{kStonePale, 7 + std::min(light, 0)};
    const uint8_t ramp = w.brick ? static_cast<uint8_t>(kBrick) : static_cast<uint8_t>(kStone);
    if (f.face == Face::south) return Paint{ramp, 5 + light + (f.u < 1.0 ? 1 : 0) - (f.v < 1.0 ? 1 : 0)};
    return Paint{ramp, f.band + light - 1};
}

// The slits of a tower's face, where (u from the middle of the face, v up from its foot) one is: 1 the slit, 2 its sill
// of pale stone, 0 none. On its axis, one to a storey of its height; on a broad face a row of three on its lowest.
int slit_at(const Scale& S, double u, double v, double z_top, bool three) {
    const double half = S.pick(0.5, 1.0, 1.0), high = S.d(12);
    for (double v0 = S.d(24); v0 + high < z_top - S.d(20); v0 += S.d(40)) {
        if (three) {
            for (const double c : {-S.d(18), 0.0, S.d(18)}) {
                if (std::fabs(u - c) <= half && v >= v0 && v < v0 + high) return 1;
                if (std::fabs(u - c) <= half + 1.0 && v >= v0 - 1.0 && v < v0) return 2;
            }
        } else {
            if (std::fabs(u) <= half && v >= v0 && v < v0 + high) return 1;
            if (std::fabs(u) <= half + 1.0 && v >= v0 - 1.0 && v < v0) return 2;
        }
        three = false;
    }
    return 0;
}

void draw_rampart(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    (void)frame;
    const Plan P = plan_rampart(s);
    const Nums K(P.architecture);
    const World w(S, s, P, tint, weather);
    const double T = S.T, W = P.w * T;
    const double t = P.t * T, zw = P.zw * T, so = (P.ys + P.t) * T;
    Solids sol(p, w.V);
    const uint64_t seed = hash3(s.seed, 1, 0xa11);
    const double mw = K.merlon_w * T, mh = K.merlon_h * T, md = kMerlonD * T, step = K.merlon_step * T;
    const bool far = part != 2, near = part != 1;
    // the merlons an old wall has lost: a merlon falls as its mirror image about the gate does (k counts it so that the two
    // count alike, wall names the row, or the pair of rows, it stands in)
    const auto fallen = [&](int k, int wall) { return weather >= 2 && hash3(seed, k, wall) % 7 == 0; };
    const auto wall_skin = [&w, seed](double x0) {
        return [&w, seed, x0](const Surf& f) -> Paint {
            if (f.face == Face::top) return walk(w, f, seed);
            if (f.face == Face::south) return masonry(w, f, f.p.x - x0, f.v, -1, seed);
            return Paint{w.brick ? kBrick : kStone, 3};
        };
    };
    const auto merlon_skin = [&w](int light) { return [&w, light](const Surf& f) { return merlon(w, f, light); }; };
    // a row of merlons along an edge of a walk that runs east and west, on the ground from y0 to y1, from x0 to x1: laid
    // from its west end, or (from_east) from its east end, so that two rows either side of the gatehouse are mirror images
    // (their merlons counted from the gatehouse); a row that is its own mirror image (own) counts its merlons from its
    // nearer end
    const auto merlons_x = [&](double x0, double x1, double y0, double y1, double z, int wall, bool from_east = false, bool own = false) {
        int n = 0;
        for (double d = (step - mw) / 2; d + mw <= x1 - x0 + 1e-9; d += step) ++n;
        int k = 0;
        for (double d = (step - mw) / 2; d + mw <= x1 - x0 + 1e-9; d += step, ++k) {
            const double x = from_east ? x1 - d - mw : x0 + d;
            if (!fallen(own ? std::min(k, n - 1 - k) : k, wall)) sol.box(V3{x, y0, z}, V3{x + mw, y1, z + mh}, merlon_skin(0));
        }
    };
    // ... along an edge of a walk that runs north and south
    const auto merlons_y = [&](double x0, double x1, double y0, double y1, int wall) {
        int k = 0;
        for (double y = y0 + step / 2; y + 2 * mw <= y1 + 1e-9; y += 2 * step, ++k)
            if (!fallen(k, wall)) sol.box(V3{x0, y, zw}, V3{x1, y + 2 * mw, zw + mh}, merlon_skin(0));
    };
    // a string course of stone that stands out under a walk, along a face that looks to the south
    const auto string_course = [&](double x0, double x1, double y, double z) {
        const double out = S.pick(1.0, 1.5, 2.0);
        sol.box(V3{x0, y, z - S.d(5)}, V3{x1, y + out, z - S.d(2)}, [&w](const Surf& f) -> Paint {
            if (f.face == Face::top) return w.snowy ? Paint{kSnow, 7} : Paint{kStonePale, 7};
            return Paint{kStonePale, f.v > 2.0 ? 6 : 4};
        });
    };
    // ---- a tower: a square block or a round one, slits on its axis, quoins on a square one of brick; battlements round
    // its platform, or a pyramid or a cone of slate with a finial
    const auto draw_tower = [&](const Tower& tw) {
        const double cx = tw.x * T, cy = tw.y * T, a = tw.half * T, z = tw.zw * T;
        const bool three = tw.role == Tower::corner && !tw.round && !S.small();
        const uint64_t ts = hash3(seed, cell(cx), cell(cy));
        if (tw.round) {
            sol.cylinder(V3{cx, cy, 0}, a, z, [&w, z, ts](const Surf& f) -> Paint {
                if (f.face == Face::top) return walk(w, f, ts);
                const int light = f.band >= 6 ? 1 : (f.band <= 3 ? -1 : 0);
                const int sl = slit_at(w.S, f.u, f.v, z, false);
                if (sl == 1) return Paint{kJoint, f.v < w.S.d(14) ? 1 : 0};
                if (sl == 2) return Paint{kStonePale, 6};
                return masonry(w, f, f.u, f.v, light, ts);
            });
        } else {
            sol.box(V3{cx - a, cy - a, 0}, V3{cx + a, cy + a, z}, [&w, cx, a, z, three, ts](const Surf& f) -> Paint {
                if (f.face == Face::top) return walk(w, f, ts);
                const Scale& S2 = w.S;
                const double u = f.p.x - cx;
                const int sl = slit_at(S2, u, f.v, z, three);
                if (sl == 1) return Paint{kJoint, f.v < S2.d(14) ? 1 : 0};
                if (sl == 2) return Paint{kStonePale, 6};
                if (w.brick) {
                    // quoins of stone at its corners, long and short in turn
                    const int q = cell(f.v / S2.d(8));
                    const double qw = q % 2 ? S2.d(9) : S2.d(15);
                    if (f.p.x - (cx - a) < qw || (cx + a) - f.p.x < qw) {
                        if (floor_mod(cell(f.v), S2.px(8)) == 0) return Paint{kJoint, 3};
                        return Paint{kStonePale, f.p.x - (cx - a) < 1.0 ? 7 : ((cx + a) - f.p.x < 1.0 ? 3 : 5)};
                    }
                }
                return masonry(w, f, u, f.v, f.p.x - (cx - a) < 1.0 ? 0 : -1, ts);
            });
            // a string course round it under its top
            sol.box(V3{cx - a - S.d(1), cy - a - S.d(1), z - S.d(8)}, V3{cx + a + S.d(1), cy + a + S.d(1), z - S.d(5)}, [&w](const Surf& f) -> Paint {
                if (f.face == Face::top) return w.snowy ? Paint{kSnow, 7} : Paint{kStonePale, 7};
                return Paint{kStonePale, f.v > 1.5 ? 6 : 4};
            });
        }
        if (tw.roofed) {
            // a roof of slate: a pyramid over a square, a cone over a round one; courses along its eaves; a finial on its point
            const double over = kTowerOver * T, thick = kTowerThick * T;
            const auto slate = [&w, ts](const Surf& f) -> Paint {
                if (w.snowy) return Paint{f.n.x > 0.3 ? kSnowShade : kSnow, 7};
                const int light = f.band >= 7 ? 1 : (f.band >= 5 ? 0 : -1);
                const int ch = w.S.px(5), course = floor_div(cell(f.v), ch), rr = floor_mod(cell(f.v), ch);
                const int lu = floor_mod(cell(f.u) + course * 3 + static_cast<int>(hash3(ts, course, 1) % 7), w.S.px(9));
                int tone = rr == ch - 1 ? 6 : (rr == 0 ? 3 : 5);
                if (lu == 0) tone = 3;
                return Paint{kSlate, tone + light};
            };
            double top = 0;
            if (tw.round) {
                add_cone_roof(sol, cx, cy, a, z, tw.pitch, over, thick, slate);
                top = z - tw.pitch * over + thick + tw.pitch * (a + over);
            } else {
                sol.box(V3{cx - a - over, cy - a - over, z}, V3{cx + a + over, cy + a + over, z + thick}, [&w](const Surf& f) -> Paint {
                    if (f.face == Face::top) return w.snowy ? Paint{kSnow, 7} : Paint{kSlateDark, 4};
                    return Paint{kSlateDark, f.v > 1.0 ? 4 : 2};
                });
                sol.pyramid(V3{cx, cy, z + thick}, a + over, a + over, tw.pitch * (a + over), slate);
                top = z + thick + tw.pitch * (a + over);
            }
            sol.cylinder(V3{cx, cy, top - S.d(2)}, S.pick(0.7, 0.9, 1.1), S.d(6), [&w](const Surf& f) -> Paint { return Paint{w.snowy ? kSnow : kStonePale, f.band}; });
        } else if (tw.round) {
            // battlements round the rim of its platform
            const int n = 12;
            for (int k = 0; k < n; ++k) {
                double sn = 0, cs = 1;
                detmath::sincos_sym(static_cast<double>(k) / n, sn, cs);
                const double mx = cx + (a - mw) * sn, my = cy - (a - mw) * cs;
                sol.box(V3{mx - mw / 2, my - mw / 2, z}, V3{mx + mw / 2, my + mw / 2, z + mh}, merlon_skin(0));
            }
        } else {
            // battlements along the edges of its platform: the front and the back, from corner to corner as near a step
            // apart as lets the row be its own mirror image; then the sides between them. (A merlon of the front falls as
            // its mirror image does, on this tower and on the tower that is its mirror image about the gate.)
            const int gaps = std::max(1, static_cast<int>(std::lround((2 * a - mw) / step)));
            const double pitch = (2 * a - mw) / gaps;
            const int row = 50 + 97 * static_cast<int>(std::lround(std::fabs(cx - W / 2) / (T / 8))) + static_cast<int>(std::lround(cy / (T / 8)));
            for (int k = 0; k <= gaps; ++k) {
                const double x = cx - a + k * pitch;
                if (!fallen(std::min(k, gaps - k), row)) sol.box(V3{x, cy + a - md, z}, V3{x + mw, cy + a, z + mh}, merlon_skin(0));
                sol.box(V3{x, cy - a, z}, V3{x + mw, cy - a + md, z + mh}, merlon_skin(0));
            }
            for (double y = cy - a + step; y + mw <= cy + a - step + 1e-9; y += step) {
                sol.box(V3{cx - a, y, z}, V3{cx - a + mw, y + mw, z + mh}, merlon_skin(1));
                sol.box(V3{cx + a - mw, y, z}, V3{cx + a, y + mw, z + mh}, merlon_skin(-1));
            }
        }
    };
    // ---- the far side: the north wall (its walk, the face it turns to the court with a string course under the walk, its
    // merlons on its far edge), the side walls (their walks, merlons on their outer edges), the towers behind
    if (far) {
        const double y0 = P.yn * T, y1 = y0 + t;
        sol.box(V3{0, y0, 0}, V3{W, y1, zw}, wall_skin(0));
        merlons_x(0, W, y0, y0 + md, zw, 1, false, true);
        string_course(t, W - t, y1, zw);
        for (const bool east : {false, true}) {
            const double x0 = east ? W - t : 0;
            sol.box(V3{x0, y0, 0}, V3{x0 + t, so, zw}, wall_skin(x0));
            merlons_y(east ? W - mw : 0, east ? W : mw, y1, P.ys * T, 2);
        }
        for (const Tower& tw : P.towers)
            if (tw.part == 1) draw_tower(tw);
    }
    // ---- the near side: the south wall (its walk, its outer face with a batter at its foot and a string course under the
    // walk, merlons on its outer edge, broken by the gatehouse), the towers before it, the gatehouse
    if (near) {
        const Plan::Gate& g = P.gate;
        const double gx0 = g.x0 * T, gx1 = g.x1 * T;
        sol.box(V3{0, P.ys * T, 0}, V3{W, so, zw}, wall_skin(0));
        merlons_x(0, gx0, so - md, so, zw, 4, true);
        merlons_x(gx1, W, so - md, so, zw, 4);
        string_course(0, gx0, so, zw);
        string_course(gx1, W, so, zw);
        const double batter = S.d(6), bout = S.pick(1.0, 1.5, 2.0);
        for (const auto& [a, b] : {std::pair<double, double>{0, gx0}, {gx1, W}})
            sol.box(V3{a, so, 0}, V3{b, so + bout, batter}, [&w, batter](const Surf& f) -> Paint {
                if (f.face == Face::top) return w.snowy ? Paint{kSnow, 7} : Paint{kStonePale, 6};
                return Paint{kStonePale, f.v > batter - 1.5 ? 6 : 4};
            });
        for (const Tower& tw : P.towers)
            if (tw.part == 2) draw_tower(tw);
        // the gatehouse: a block of masonry over the gateway; the arch of voussoirs, dark inside, the portcullis drawn up
        // into it; two banners down its front, mirror images about the gate; battlements, or a hipped roof of slate
        const double gy0 = g.y0 * T, gy1 = g.y1 * T, gz = g.zw * T, gc = (gx0 + gx1) / 2, half = g.arch_w * T / 2, spring = g.arch_h * T - half;
        const uint8_t cloth = static_cast<uint8_t>(kGreen + (s.paint == 0 ? 2 : (s.paint == 1 ? 1 : (s.paint == 2 ? 0 : 3))));
        const double ring = S.d(6), bars = S.d(6), jamb = S.d(4);
        const double stone_angle = S.pick(0.40, 0.32, 0.26), joint_angle = S.pick(0.09, 0.07, 0.05);
        const bool banners = !g.twin;
        sol.box(V3{gx0, gy0, 0}, V3{gx1, gy1, gz}, [&, gc, half, spring, ring, bars, jamb, stone_angle, joint_angle, cloth, gx0, gx1, gz, banners](const Surf& f) -> Paint {
            if (f.face == Face::top) return walk(w, f, seed);
            if (f.face != Face::south) return Paint{w.brick ? kBrick : kStone, 3};
            const double dx = f.p.x + 0.0 - gc, dz = f.v - spring;
            const bool inside = std::fabs(dx) < half && (f.v < spring || dx * dx + dz * dz < half * half);
            const bool rim = !inside && (f.v < spring ? std::fabs(dx) < half + jamb : dx * dx + dz * dz < (half + ring) * (half + ring));
            if (inside) {
                // dark inside; the bars of the portcullis drawn up into the head of the arch
                const double down = spring + half - f.v;
                const int bx = floor_mod(cell(dx + w.S.d(3)) + 4096, w.S.px(7)), by = floor_mod(cell(down), w.S.px(8));
                if (down < bars + half && (bx == 0 || by == 0)) return Paint{kIron, bx == 0 && by == 0 ? 5 : 3};
                return Paint{w.brick ? kMortar : kJoint, down < w.S.d(10) ? 0 : 1};
            }
            if (rim) {
                if (f.v < spring) return Paint{kStonePale, dx < 0 ? 6 : 4};  // the jambs
                const double an = std::atan2(dz, dx) + 3.14159265358979;
                const int stone = static_cast<int>(std::floor(an / stone_angle));
                const bool joint = !w.S.small() && std::fmod(an, stone_angle) < joint_angle;
                return Paint{joint ? kJoint : kStonePale, joint ? 3 : (dx < 0 ? 6 : 5) - (stone % 3 == 0 ? 1 : 0)};
            }
            if (banners) {
                // the banners: from under the top down the front, either side of the arch, a chevron of ochre on each
                const double bw = w.S.d(10), tail = w.S.d(24), chevron = w.S.d(8), drop = w.S.d(40);
                for (const double bx : {gx0 + w.S.d(8), gx1 - w.S.d(8) - bw}) {
                    const double u = f.p.x - bx, v = gz - w.S.d(12) - f.v;
                    if (u < 0 || u >= bw || v < 0 || v >= drop) continue;
                    const double across = std::fabs(u * 2 - (bw - 1));
                    if (v > tail && across < (v - tail) * 2 - 1) break;  // the swallowtail
                    int tone = u < 1 ? 6 : (u >= bw - 1 ? 3 : 5);
                    if (v < 1) tone = 7;
                    const bool mark = across + 2 * (v - chevron) >= 0 && across + 2 * (v - chevron) < w.S.d(4);
                    return Paint{mark ? static_cast<uint8_t>(kOchre) : cloth, mark ? tone + 1 : tone};
                }
            }
            return masonry(w, f, f.p.x - gx0, f.v, 0, seed ^ 0x6a7e);
        });
        string_course(gx0, gx1, gy1, gz);
        if (g.roofed) {
            Roof r;
            r.kind = Roof::hip;
            r.x0 = gx0, r.x1 = gx1, r.y0 = gy0, r.y1 = gy1, r.zw = gz, r.pitch = K.gate_pitch, r.over = S.d(2), r.thick = S.d(3);
            add_roof(sol, r, [&w](const Surf& f) -> Paint {
                if (f.face == Face::south) return Paint{kBeam, f.v > 1.0 ? 5 : 2};
                if (w.snowy) return Paint{f.slope == 1 ? kSnowShade : kSnow, 7};
                const int light = f.slope == 0 ? 0 : (f.slope == 1 ? -1 : 1);
                const int ch = w.S.px(6), rr = floor_mod(cell(f.v * (f.slope == 0 ? 1.4 : 1.0)), ch);
                return Paint{kSlate, (rr == 0 ? 3 : (rr == ch - 1 ? 6 : 5)) + light};
            });
        } else {
            merlons_x(gx0, gx1, gy1 - md, gy1, gz, 6, false, true);
            merlons_x(gx0, gx1, gy0, gy0 + md, gz, 7, false, true);
        }
    }
    // ---- light and shadow
    const int n = sol.count();
    sol.shade(0, n);
    sol.shade_front(0, n, [](int, int face) { return face == static_cast<int>(Face::south); });
    sol.outline(0, n);
    sol.shadow(0, n, kThingShade, kThingShade2);
}

// --------------------------------------------------------------- the kind --

void settle_rampart(Building& s, FeatureRng& rng) {
    const bool tall = rng.chance(0.35);
    const int wall = rng.chance(0.7) ? 0 : 1;
    const int roof = rng.below(2);
    const int paint = rng.below(4);
    const int shape = rng.below(2);
    if (s.storeys < 0) s.storeys = tall ? 1 : 0;
    if (s.wall < 0) s.wall = wall;
    if (s.roof < 0) s.roof = roof;
    if (s.paint < 0) s.paint = paint;
    if (s.shape < 0) s.shape = shape;
}

// How many rows of the court show, for a rampart of these sizes and choices (the seed does not change them).
double court_rows(const Building& b) {
    Plan P;
    Spec s = spec_of(b);
    return lay_out(s, P);
}

// The court must show three tiles of ground at least. (Counted in tiles: the same at every size of tile.)
std::string refuse_rampart(const Scale&, const Building& b) {
    Building t = b;
    if (t.storeys < 0) t.storeys = 0;
    if (t.roof < 0) t.roof = 0;
    if (t.shape < 0) t.shape = 0;
    const double rows = court_rows(t);
    if (rows >= 3.0 - 1e-9) return "";
    int need = b.h + 1;
    for (; need < 256; ++need) {
        Building u = t;
        u.h = need;
        if (court_rows(u) >= 3.0 - 1e-9) break;
    }
    const int court = static_cast<int>(std::max(0.0, std::floor(rows + 1e-9)));
    return "its court would be " + std::to_string(court) + (court == 1 ? " tile" : " tiles") + " high; a rampart of this height needs " + std::to_string(need) +
           " tiles of height at least";
}

std::vector<Box> rampart_ground(const Scale&, const Building& b) {
    const Plan P = plan_rampart(b);
    const Projection V = standing_view(b.h);
    // the tiles its walls cover on the screen: the north wall down to the foot of its inner face (and of its towers), the
    // south wall from the back edge of its walk, the side walls between them, as wide as they are thick
    double north_row = V.row(V3{0, P.yn + P.t, 0});
    for (const Tower& t : P.towers)
        if (t.part == 1 && t.role == Tower::corner) north_row = std::max(north_row, V.row(V3{0, t.y + t.half, 0}));
    const int north = static_cast<int>(std::ceil(north_row - 1e-9)), south = static_cast<int>(std::floor(V.row(V3{0, P.ys, P.zw}) + 1e-9));
    const int side = static_cast<int>(std::ceil(P.t - 1e-9));
    return {{0, 0, b.w, north}, {0, south, b.w, b.h}, {0, north, side, south}, {b.w - side, north, b.w, south}};
}

std::vector<BuildingOpening> rampart_openings(const Scale& S, const Building& b) {
    const Plan P = plan_rampart(b);
    const int T = S.T, cx = static_cast<int>(std::lround((P.gate.x0 + P.gate.x1) / 2 * T)), half = static_cast<int>(std::lround(P.gate.arch_w * T / 2));
    return {{true, cx - half, T * b.h - static_cast<int>(std::lround(P.gate.arch_h * T)), cx + half, T * b.h}};
}

bool rampart_moves(const Building&) { return false; }

}  // namespace

const Kind& rampart_kind() {
    static const Kind kind = {
        {"rampart", 12, 14, 64, 64, "a town wall round a court: walls with walks and battlements, towers at the corners and on long walls, a gatehouse in the south wall"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"stone", "brick"}},
            {"roof", {"battlements", "slate"}},
            {"shape", {"square", "round"}},
            {"paint", {"red", "blue", "green", "ochre"}},
        },
        settle_rampart,
        refuse_rampart,
        draw_rampart,
        true,
        rampart_openings,
        rampart_ground,
        rampart_moves,
    };
    return kind;
}

}  // namespace spritegen::tiles::building_detail
