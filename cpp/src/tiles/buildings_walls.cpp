// Tile generator: a town wall, a rampart around a court (see buildings.hpp).
//
// The rectangle of a rampart is a ring: a wall along each of its sides, a
// tower at each corner and a gatehouse in the middle of the south wall. The
// court inside is left to the map: its ground shows, and houses may stand in
// it. Seen from above and in front, the north wall shows its walk and the
// face it turns to the court; the side walls show their walks; the south wall
// shows its walk and its outer face, with the gate in it.
//
// The walls stand in a world that is seen at a slant: a point at height z
// above the ground at (gx, gy) is drawn at (gx, gy - z). The ground plan is
// laid so that the walk of the north wall starts at the top of the rectangle
// and the foot of the south wall is its bottom.
//
// Its lengths are given for tiles of 32 pixels and scaled for the tile in
// hand. Those of the plan are all multiples of eight, so that they come out
// whole at every size and the court is the same in tiles at every size.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles::building_detail {

namespace {

const int kThick = 40;   // a wall, on the ground
const int kTower = 72;   // a corner tower, on the ground, each way
const int kMerlon = 10;  // how high the merlons stand above a walk
const int kGate = 48;    // the gateway: its width ...
const int kGateHigh = 68;  // ... and its height

int face_of(const Scale& S, const Building& b) { return S.px(b.storeys == 1 ? 128 : 96); }

// Where the parts lie, in pixels of the rectangle (screen) and of the ground.
struct Ring {
    int W = 0, H = 0;
    int top = 32;  // the walk of the north wall starts this far down, so that the towers behind have room above it
    int Hf = 96;   // the height of the walls
    int Ht = 128;  // of the towers
    int G0 = 128;  // the ground row of the north wall's outer side
    int thick = kThick, tower = kTower, merlon = kMerlon, gate = kGate, gate_high = kGateHigh;  // (at the size of the tiles)
    // the court, on screen: [cx0, cx1) x [cy0, cy1)
    int cx0 = 0, cx1 = 0, cy0 = 0, cy1 = 0;
    int gate_x0 = 0, gate_x1 = 0;  // the gatehouse
};

Ring ring_of(const Scale& S, const Building& b) {
    Ring r;
    r.W = S.T * b.w;
    r.H = S.T * b.h;
    r.thick = S.px(kThick);
    r.tower = S.px(kTower);
    r.merlon = S.px(kMerlon);
    r.gate = S.px(kGate);
    r.gate_high = S.px(kGateHigh);
    r.top = S.px(32);
    r.Hf = face_of(S, b);
    r.Ht = r.Hf + S.px(32);
    r.G0 = r.Hf + r.top;
    r.cx0 = r.thick;
    r.cx1 = r.W - r.thick;
    r.cy0 = r.top + r.thick + r.Hf;   // below the face of the north wall
    r.cy1 = r.H - r.thick - r.Hf;     // above the walk of the south wall
    r.gate_x0 = r.W / 2 - r.gate / 2 - S.px(20);
    r.gate_x1 = r.W / 2 + r.gate / 2 + S.px(20);
    return r;
}

// ----------------------------------------------------------- materials --

struct Mason {
    const Building& b;
    Scale S;
    uint8_t face, pale, joint;  // ramps
    bool brick;
    // A pixel of masonry on a face: (u, v) where it lies on the face, v
    // counted up from the foot, and the tone the face has in its light.
    // (Bricks of courses of four rows on tiles of 32, three on smaller ones;
    // blocks of stone in courses of eight rows, and in proportion.)
    void face_px(Pic& p, int x, int y, int u, int v, int light) const {
        if (brick) {
            const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10), bond = bl / 2;
            const int course = v / bc, lv = v % bc;
            const int lu = floor_mod(u + (course % 2) * bond, bl);
            if (lv == bc - 1 || lu == bl - 1) {
                p.put(x, y, joint, 4 + light);
                return;
            }
            const uint64_t r = hash3(b.seed, course, floor_div(u + (course % 2) * bond, bl));
            const uint8_t ramp = r % 9 == 0 ? static_cast<uint8_t>(kBrickBurnt) : (r % 9 == 1 ? static_cast<uint8_t>(kBrickOrange) : face);
            p.put(x, y, ramp, (lv == bc - 2 ? 6 : (lv == 0 ? 4 : 5)) + light - ((r >> 8) % 3 == 0 ? 1 : 0));
            return;
        }
        const int sc = S.px(8);
        const int course = v / sc, lv = v % sc;
        const int off = static_cast<int>(hash3(b.seed, course, 3) % static_cast<uint64_t>(S.px(16)));
        // blocks of 14 to 25 pixels on tiles of 32, the joints of one course apart from those of the next
        int start = -off, block = 0, len = 0;
        for (;;) {
            len = S.px(14) + static_cast<int>(hash3(b.seed, course * 977 + block, 5) % static_cast<uint64_t>(S.px(12)));
            if (start + len > u) break;
            start += len;
            ++block;
        }
        const int lu = u - start;
        if (lv == 0 || lu == len - 1) {
            p.put(x, y, joint, 3 + light);
            return;
        }
        const uint64_t r = hash3(b.seed, course * 977 + block, 9);
        const uint8_t ramp = r % 6 == 0 ? pale : (r % 6 == 1 ? static_cast<uint8_t>(kStoneWarm) : face);
        int tone = 5 + light + static_cast<int>((r >> 8) % 3) - 1;
        if (lv == sc - 1) tone += 1;       // the top of a block, in the light
        else if (lv == 1) tone -= 1;       // its foot
        if (lu == 0) tone += 1;            // its left side
        else if (lu == len - 2) tone -= 1;
        p.put(x, y, ramp, tone);
    }
    // A pixel of a walk or a platform, seen from above: flagstones.
    void top_px(Pic& p, int x, int y, int light) const {
        const int fr = S.px(12), fl = S.px(18);  // a row of flags, a flag
        const int row = floor_div(y, fr), ly = floor_mod(y, fr);
        const int off = static_cast<int>(hash3(b.seed, row, 17) % static_cast<uint64_t>(fl));
        const int col = floor_div(x + off, fl), lx = floor_mod(x + off, fl);
        if (ly == fr - 1 || lx == fl - 1) {
            p.put(x, y, joint, 4 + light);
            return;
        }
        const uint64_t r = hash3(b.seed, row * 1013 + col, 21);
        int tone = 6 + light + ((r & 3) == 0 ? -1 : ((r & 3) == 1 ? 1 : 0)) - 1;
        if (ly == 0) tone += 1;
        p.put(x, y, (r >> 4) % 9 == 0 ? pale : static_cast<uint8_t>(kStone), tone);  // the walks are of stone, also on a wall of brick
    }
};

// A merlon: a block of masonry standing on a walk, w wide and kMerlon high
// (on tiles of 32), its foot on screen row y (the edge of the walk it stands
// on), x0 its left. Its top shows above its front.
void merlon(Pic& p, const Mason& m, int x0, int w, int y, int light) {
    const int high = m.S.px(kMerlon);
    for (int k = 0; k < high; ++k)
        for (int u = 0; u < w; ++u) {
            int tone = 5 + light;
            if (u == 0) tone += 1;
            if (u == w - 1) tone -= 2;
            if (k == 0) tone -= 1;
            p.put(x0 + u, y - 1 - k, m.brick ? m.face : m.face, tone);
        }
    for (int u = 0; u < w; ++u) p.put(x0 + u, y - 1 - high, m.pale, 7 + std::min(light, 0));  // the coping, in the light
}

// A square tower: its ground at [gx0, gx0 + tower) x [gy0, gy0 + tower),
// standing Ht high; its top (battlements or a pyramid of slate) and its south
// face, with arrow slits.
void tower(const Scale& S, Pic& p, const Mason& m, const Ring& r, int gx0, int gy0, bool slate, bool snowy, int weather) {
    const int kTower = r.tower, kMerlon = r.merlon;  // (at the size of the tiles)
    const int top = gy0 - r.Ht, front = gy0 + kTower - r.Ht;  // screen rows: the top surface, the top of the face
    // the face
    for (int y = front; y < gy0 + kTower; ++y)
        for (int x = gx0; x < gx0 + kTower; ++x) {
            const int v = gy0 + kTower - 1 - y;
            m.face_px(p, x, y, x - gx0, v, -1);
            if (x == gx0) p.shade(x, y, 1);
            if (x == gx0 + kTower - 1) p.shade(x, y, -2);
        }
    // a string course under the top, and the slits (a pixel wide on tiles of 16)
    for (int x = gx0; x < gx0 + kTower; ++x) {
        p.put(x, front + S.px(6), m.pale, 6);
        p.put(x, front + S.px(6) + 1, m.pale, 4);
        p.put(x, front + S.px(6) + 2, m.joint, 2);
    }
    const int slit = S.px(12), wide = S.small() ? 1 : 2;
    for (const int sx : {gx0 + kTower / 2 - 1, gx0 + kTower / 4 - 1, gx0 + 3 * kTower / 4 - 1})
        for (const int sy : {front + S.px(24), front + S.px(64)}) {
            if (sy + slit > gy0 + kTower - slit) continue;
            if (sx != gx0 + kTower / 2 - 1 && sy != front + S.px(24)) continue;
            for (int k = 0; k < slit; ++k) {
                p.put(sx, sy + k, m.joint, k < 2 ? 1 : 0);
                if (wide == 2) p.put(sx + 1, sy + k, m.joint, 1);
            }
            for (int x = sx - 1; x <= sx + wide; ++x) p.put(x, sy - 1, m.pale, x == sx + wide ? 5 : 6);
        }
    if (slate) {
        // A pyramid of slate on the top: four faces up to a point above its
        // middle, kSpire times as high as half the top is wide (the eaves
        // overhang the walls by two pixels on tiles of 32). Seen as everything
        // is (a point z above the ground at a depth gy on row gy - z), its
        // south face is a triangle from the front corners of the eaves up to
        // the point; its west and east faces are seen from above, between the
        // eaves along the sides of the top, straight up the screen, and the
        // hips; its north face, steeper than the line of sight, is hidden.
        // Courses run along each face's eave: across the south face, up the
        // screen on the sides, their butts toward the eaves. The south face
        // is in plain light, the west one lit, the east one in shade.
        const double kSpire = 1.75;
        const int e = S.px(2), ex0 = gx0 - e, ex1 = gx0 + kTower + e, ey0 = top - e, ey1 = front + e;  // the eaves
        const double cx = gx0 + kTower / 2.0, half = cx - ex0, ay = (ey0 + ey1) / 2.0 - kSpire * half;  // the middle; the point
        const int ch = S.px(6), sw = S.px(10), cs = S.px(5);  // a course of the south face, a slate; a course of a side
        for (int y = static_cast<int>(std::floor(ay)); y < ey1; ++y)
            for (int x = ex0; x < ex1; ++x) {
                const double X = x + 0.5, Y = y + 0.5, off = std::abs(X - cx);
                if (Y < ay + (ey0 - ay) * off / half) continue;  // above the hips behind
                const int face = Y >= ay + (ey1 - ay) * off / half ? 0 : (X < cx ? 1 : 2);
                int rr;      // where in its course: 0 under the course above, the last its butt
                int last;    // the last of a course
                uint64_t q;  // its slate
                if (face == 0) {
                    const int r = ey1 - 1 - y, course = r / ch;  // rows up from the eave
                    rr = ch - 1 - r % ch, last = ch - 1;
                    q = hash3(m.b.seed, course, floor_div(x + course * (sw / 2), sw));
                } else {
                    const int c = face == 1 ? x - ex0 : ex1 - 1 - x, course = c / cs;  // columns in from the eave
                    rr = cs - 1 - c % cs, last = cs - 1;
                    const int u = y + static_cast<int>(std::lround(kSpire * c));  // the depth, as on the ground: the same along a slate's joint
                    q = hash3(m.b.seed, course + 1000 * face, floor_div(u + course * (sw / 2), sw));
                }
                if (snowy) {
                    p.put(x, y, face == 2 ? kSnowShade : kSnow, rr == 0 ? 6 : 7);  // the courses show through faintly
                    continue;
                }
                const int tone = (rr == 0 ? 3 : (rr == last ? 6 : 5)) + (face == 1 ? 1 : (face == 2 ? -2 : 0));
                p.put(x, y, kSlate, tone - (q % 7 == 0 ? 1 : 0));
            }
        // the hips, in front and behind; the eaves along the front and the sides; a finial on the point
        const int px = static_cast<int>(cx), py = static_cast<int>(std::floor(ay));
        const uint8_t lit_hip = snowy ? static_cast<uint8_t>(kSnow) : static_cast<uint8_t>(kSlate), dark_hip = snowy ? static_cast<uint8_t>(kSnowShade) : static_cast<uint8_t>(kSlateDark);
        const int lit_tone = snowy ? 8 : 7;
        line(px - 1, py, ex0, ey1 - 1, [&](int x, int y) { p.put(x, y, lit_hip, lit_tone); });
        line(px, py, ex1 - 1, ey1 - 1, [&](int x, int y) { p.put(x, y, dark_hip, snowy ? 4 : 2); });
        line(px - 1, py, ex0, ey0, [&](int x, int y) { p.put(x, y, lit_hip, lit_tone); });
        line(px, py, ex1 - 1, ey0, [&](int x, int y) { p.put(x, y, dark_hip, snowy ? 5 : 3); });
        for (int y = ey0; y < ey1; ++y) p.put(ex0, y, lit_hip, snowy ? 8 : 6), p.put(ex1 - 1, y, kSlateDark, 1);
        for (int x = ex0; x < ex1; ++x) p.put(x, ey1, kSlateDark, 1);
        p.put(px - 1, py - 1, m.pale, 7), p.put(px, py - 1, m.pale, 6), p.put(px - 1, py - 2, m.pale, 6);
    } else {
        for (int y = top; y < front; ++y)
            for (int x = gx0; x < gx0 + kTower; ++x) {
                if (snowy) p.put(x, y, kSnow, 7 - ((x + y) % 9 == 0 ? 1 : 0));
                else m.top_px(p, x, y, 0);
            }
        // battlements round the top: along the back, the sides, and the front
        const int mw = S.px(8), step = S.px(16), side = S.px(3);  // a merlon, from one to the next; seen from the side
        static const int lit[3] = {6, 5, 4}, dark[3] = {4, 3, 2};
        for (int x = gx0; x + mw <= gx0 + kTower; x += step) merlon(p, m, x, mw, top + S.px(3), 0);
        for (int y = top + S.px(3); y < front; y += step)
            for (int k = 0; k < kMerlon; ++k)
                for (int u = 0; u < side; ++u) {
                    const int i = side == 3 ? u : (u == 0 ? 0 : 2);
                    p.put(gx0 + u, y - k, m.face, lit[i]);
                    p.put(gx0 + kTower - side + u, y - k, m.face, dark[i]);
                }
        for (int x = gx0; x + mw <= gx0 + kTower; x += step) {
            if (weather >= 2 && hash3(m.b.seed, x, gy0) % 5 == 0) continue;  // a merlon fallen
            merlon(p, m, x, mw, front, -1);
        }
    }
}

// --------------------------------------------------------------- choices --

void settle_rampart(Building& s, FeatureRng& rng) {
    const bool tall = rng.chance(0.35);
    if (s.storeys < 0) s.storeys = tall ? 1 : 0;
    const int wall = rng.chance(0.7) ? 0 : 1;
    if (s.wall < 0) s.wall = wall;
    const int roof = rng.below(2);
    if (s.roof < 0) s.roof = roof;
    const int paint = rng.below(4);
    if (s.paint < 0) s.paint = paint;
}

// The court must be three tiles high at least (the walls are of the same
// size in tiles at every size of tile, and so is this).
std::string refuse_rampart(const Scale& S, const Building& b) {
    const Ring r = ring_of(S, b);
    const int T = S.T, least = S.px(96);
    if (r.cy1 - r.cy0 < least)
        return "its court would be " + std::to_string(std::max(0, r.cy1 - r.cy0) / T) + " tiles high; a rampart of this height needs " +
               std::to_string((r.top + 2 * r.thick + 2 * r.Hf + least + T - 1) / T) + " tiles of height at least";
    return "";
}

std::vector<Box> rampart_ground(const Scale& S, const Building& b) {
    const Ring r = ring_of(S, b);
    const int T = S.T;
    const int north = (r.cy0 + T - 1) / T, south = r.cy1 / T, side = (r.thick + T - 1) / T;
    return {{0, 0, b.w, north}, {0, south, b.w, b.h}, {0, north, side, south}, {b.w - side, north, b.w, south}};
}

std::vector<BuildingOpening> rampart_openings(const Scale& S, const Building& b) {
    const Ring r = ring_of(S, b);
    return {{true, r.W / 2 - r.gate / 2, r.H - r.gate_high, r.W / 2 + r.gate / 2, r.H}};
}

bool rampart_moves(const Building&) { return false; }

// ------------------------------------------------------------------ draw --

void draw_rampart(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    (void)frame;
    const Ring r = ring_of(S, s);
    const int W = r.W, H = r.H, Hf = r.Hf;
    const int kThick = r.thick, kTower = r.tower, kMerlon = r.merlon, kGate = r.gate, kGateHigh = r.gate_high;  // (at the size of the tiles)
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";
    const Mason m{s, S, s.wall == 1 ? kBrick : kStone, kStonePale, s.wall == 1 ? kMortar : kJoint, s.wall == 1};
    const bool slate = s.roof == 1;
    TorusLayout L = patches_of(s);
    const Grid damp = L.blobs(1, life_rule("B4678/S35678"), 0.45, 30);
    const auto walk = [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                if (snowy) p.put(x, y, kSnow, 7 - ((x * 3 + y) % 11 == 0 ? 1 : 0));
                else m.top_px(p, x, y, 0);
            }
    };
    // merlons a quarter of a tile wide, half a tile apart
    const int mw = S.px(8), step = S.px(16);
    // moss and stains on a face where the damp stays: low down, where the weather has had years
    const auto weathered_face = [&](int x0, int y0, int x1, int y1) {
        if (weather == 0) return;
        const int low = S.px(weather == 1 ? 6 : 14);
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const int up = y1 - 1 - y;
                if (!patch_at(S, damp, x, y)) continue;
                if (up < low) p.put(x, y, kMoss, (x + y) % 5 == 0 ? 4 : (up == low - 1 ? 6 : 5));
                else if (weather == 2 && (floor_mod(x, S.px(11)) == S.px(3) || floor_mod(x, S.px(17)) == S.px(5)) && up < Hf - S.px(12)) p.shade(x, y, -1);  // streaks
            }
    };
    if (part != 2) {
        // ---- the far side: the north wall's walk and the face it turns to the court
        const int t = r.top;
        walk(0, t, W, t + kThick);
        for (int x = S.px(4); x + mw <= W; x += step) merlon(p, m, x, mw, t + S.px(4), 0);  // the battlements on its outer edge
        for (int y = t + kThick; y < r.cy0; ++y)
            for (int x = r.cx0; x < r.cx1; ++x) m.face_px(p, x, y, x, r.cy0 - 1 - y, -1);
        for (int x = r.cx0; x < r.cx1; ++x) p.put(x, t + kThick, m.pale, 6), p.put(x, t + kThick + 1, m.joint, 2);  // the edge of the walk
        weathered_face(r.cx0, t + kThick, r.cx1, r.cy0);
        // ---- the side walls: their walks, battlements on their outer edges
        const int side = S.px(4);  // a merlon on a side wall, seen from above
        for (const bool east : {false, true}) {
            const int x0 = east ? W - kThick : 0;
            walk(x0, t + kThick, x0 + kThick, r.cy1);
            for (int y = t + kThick + S.px(12); y < r.cy1; y += step)
                for (int k = 0; k < kMerlon; ++k)
                    for (int u = 0; u < side; ++u) {
                        const int x = east ? W - side + u : u;
                        p.put(x, y - k, m.face, u == 0 ? 6 : (u == side - 1 ? 3 : 5));
                    }
            // the inner edge drops to the court
            for (int y = t + kThick; y < r.cy1; ++y) p.put(east ? x0 : x0 + kThick - 1, y, m.joint, east ? 5 : 2);
        }
        // ---- the corner towers behind
        tower(S, p, m, r, 0, r.G0 - S.px(24), slate, snowy, weather);
        tower(S, p, m, r, W - kTower, r.G0 - S.px(24), slate, snowy, weather);
        if (part == 1) {
            cast_shadow(S, p, W, H);
            return;
        }
    }
    // ---- the near side: the south wall, its walk and its face, the gate
    const int walk_top = H - kThick - Hf, face_top = H - Hf;
    walk(0, walk_top, W, face_top);
    for (int y = face_top; y < H; ++y)
        for (int x = 0; x < W; ++x) m.face_px(p, x, y, x, H - 1 - y, -1);
    const int batter = S.px(6);
    for (int x = 0; x < W; ++x) {  // a string course under the walk, and a batter at the foot
        p.put(x, face_top, m.pale, 7);
        p.put(x, face_top + 1, m.pale, 5);
        p.put(x, face_top + 2, m.joint, 2);
        for (int k = 0; k < batter; ++k) p.put(x, H - batter + k, m.pale, k == 0 ? 6 : 4);
    }
    weathered_face(0, face_top, W, H);
    for (int x = S.px(4); x + mw <= W; x += step) {
        if (x + mw > r.gate_x0 && x < r.gate_x1) continue;
        if (weather >= 2 && hash3(s.seed, x, 1) % 7 == 0) continue;
        merlon(p, m, x, mw, face_top, 0);
    }
    // the gatehouse: two towers that stand 24 pixels above the wall (on tiles of 32), the gateway between them
    {
        const int g0 = r.gate_x0, g1 = r.gate_x1, gtop = face_top - S.px(24);
        for (int y = gtop - kThick + S.px(8); y < gtop; ++y)
            for (int x = g0; x < g1; ++x) {
                if (snowy) p.put(x, y, kSnow, 7);
                else m.top_px(p, x, y, 1);
            }
        for (int y = gtop; y < H; ++y)
            for (int x = g0; x < g1; ++x) {
                m.face_px(p, x, y, x, H - 1 - y, 0);
                if (x == g0) p.shade(x, y, 1);
                if (x == g1 - 1) p.shade(x, y, -2);
            }
        for (int x = g0; x + mw <= g1; x += S.px(12)) merlon(p, m, x, mw, gtop, 0);
        // the gateway: an arch, dark inside, the portcullis drawn up into it
        // (its voussoirs and the bars of the portcullis fewer on smaller tiles)
        const int gx = W / 2, half = kGate / 2, spring = H - kGateHigh + half;
        const int ring = S.px(6), jamb = S.px(4), bars = S.px(6);
        const double stone_angle = S.pick(0.40, 0.32, 0.26), joint_angle = S.pick(0.09, 0.07, 0.05);
        for (int y = H - kGateHigh - ring; y < H; ++y)
            for (int x = gx - half - ring; x < gx + half + ring; ++x) {
                const double dx = x + 0.5 - gx, dy = y + 0.5 - spring;
                const bool inside = std::abs(dx) < half && (y >= spring || dx * dx + dy * dy < half * half);
                const bool rim = !inside && std::abs(dx) < half + ring && (y >= spring ? std::abs(dx) < half + jamb : dx * dx + dy * dy < (half + ring) * (half + ring));
                if (inside) {
                    const int deep = y - (H - kGateHigh);
                    int tone = deep < S.px(10) ? 0 : 1;
                    const int bar_x = floor_mod(x - gx + S.px(3), S.px(7)), bar_y = floor_mod(y - (H - kGateHigh), S.px(8));
                    if (y < spring + bars && (bar_x == 0 || bar_y == 0)) {
                        p.put(x, y, kIron, bar_x == 0 && bar_y == 0 ? 5 : 3);  // the portcullis
                        if (y == spring + bars - 1 && bar_x == 0) p.put(x, y + 1, kIron, 6);  // its spikes
                        continue;
                    }
                    p.put(x, y, m.joint, tone);
                } else if (rim) {
                    // the voussoirs: stones that run out from the middle of the arch
                    const double a = std::atan2(dy, dx);
                    const int stone = static_cast<int>(std::floor((a + 3.1416) / stone_angle));
                    const bool joint = y < spring && std::abs(std::fmod(a + 3.1416, stone_angle)) < joint_angle;
                    p.put(x, y, joint ? m.joint : m.pale, joint ? 3 : (dx < 0 ? 6 : 5) - (stone % 3 == 0 ? 1 : 0));
                }
            }
        // banners down the fronts of the two towers
        const uint8_t cloth = static_cast<uint8_t>(kGreen + (s.paint == 0 ? 2 : (s.paint == 1 ? 1 : (s.paint == 2 ? 0 : 3))));
        const int bw = S.px(10), tail = S.px(24), chevron = S.px(8);  // the banner's width; where its swallowtail starts; its chevron
        for (const int bx : {g0 + S.px(6), g1 - S.px(16)})
            for (int y = gtop + S.px(10); y < gtop + S.px(40); ++y)
                for (int x = bx; x < bx + bw; ++x) {
                    const int u = x - bx, v = y - (gtop + S.px(10)), across = std::abs(u * 2 - (bw - 1));
                    if (v > tail && across < (v - tail) * 2 - 1) continue;  // the swallowtail
                    int tone = u == 0 ? 6 : (u == bw - 1 ? 3 : 5);
                    if (v == 0) tone = 7;
                    const bool mark = across + 2 * (v - chevron) >= 0 && across + 2 * (v - chevron) < S.px(4);
                    p.put(x, y, mark ? static_cast<uint8_t>(kOchre) : cloth, mark ? tone + 1 : tone);
                }
    }
    // ---- the corner towers in front
    tower(S, p, m, r, 0, H - kTower, slate, snowy, weather);
    tower(S, p, m, r, W - kTower, H - kTower, slate, snowy, weather);
    // the shadow; the court inside keeps the shadow of the wall to its west
    cast_shadow(S, p, W, H);
}

}  // namespace

const Kind& rampart_kind() {
    static const Kind kind = {
        {"rampart", 12, 14, 64, 64, "a town wall round a court: a wall on each side, a tower at each corner, a gatehouse in the south wall"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"stone", "brick"}},
            {"roof", {"battlements", "slate"}},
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
