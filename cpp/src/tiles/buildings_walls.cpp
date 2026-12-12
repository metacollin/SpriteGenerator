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

int face_of(const Building& b) { return b.storeys == 1 ? 128 : 96; }

// Where the parts lie, in pixels of the rectangle (screen) and of the ground.
struct Ring {
    int W = 0, H = 0;
    int top = 32;  // the walk of the north wall starts this far down, so that the towers behind have room above it
    int Hf = 96;   // the height of the walls
    int Ht = 128;  // of the towers
    int G0 = 128;  // the ground row of the north wall's outer side
    // the court, on screen: [cx0, cx1) x [cy0, cy1)
    int cx0 = 0, cx1 = 0, cy0 = 0, cy1 = 0;
    int gate_x0 = 0, gate_x1 = 0;  // the gatehouse
};

Ring ring_of(const Building& b) {
    Ring r;
    r.W = 32 * b.w;
    r.H = 32 * b.h;
    r.Hf = face_of(b);
    r.Ht = r.Hf + 32;
    r.G0 = r.Hf + r.top;
    r.cx0 = kThick;
    r.cx1 = r.W - kThick;
    r.cy0 = r.top + kThick + r.Hf;   // below the face of the north wall
    r.cy1 = r.H - kThick - r.Hf;     // above the walk of the south wall
    r.gate_x0 = r.W / 2 - kGate / 2 - 20;
    r.gate_x1 = r.W / 2 + kGate / 2 + 20;
    return r;
}

// ----------------------------------------------------------- materials --

struct Mason {
    const Building& b;
    uint8_t face, pale, joint;  // ramps
    bool brick;
    // A pixel of masonry on a face: (u, v) where it lies on the face, v
    // counted up from the foot, and the tone the face has in its light.
    void face_px(Pic& p, int x, int y, int u, int v, int light) const {
        if (brick) {
            const int course = v / 4, lv = v % 4;
            const int lu = floor_mod(u + (course % 2) * 5, 10);
            if (lv == 3 || lu == 9) {
                p.put(x, y, joint, 4 + light);
                return;
            }
            const uint64_t r = hash3(b.seed, course, floor_div(u + (course % 2) * 5, 10));
            const uint8_t ramp = r % 9 == 0 ? static_cast<uint8_t>(kBrickBurnt) : (r % 9 == 1 ? static_cast<uint8_t>(kBrickOrange) : face);
            p.put(x, y, ramp, (lv == 2 ? 6 : (lv == 0 ? 4 : 5)) + light - ((r >> 8) % 3 == 0 ? 1 : 0));
            return;
        }
        const int course = v / 8, lv = v % 8;
        const int off = static_cast<int>(hash3(b.seed, course, 3) % 16);
        // blocks of 14 to 25 pixels, the joints of one course apart from those of the next
        int start = -off, block = 0, len = 0;
        for (;;) {
            len = 14 + static_cast<int>(hash3(b.seed, course * 977 + block, 5) % 12);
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
        if (lv == 7) tone += 1;            // the top of a block, in the light
        else if (lv == 1) tone -= 1;       // its foot
        if (lu == 0) tone += 1;            // its left side
        else if (lu == len - 2) tone -= 1;
        p.put(x, y, ramp, tone);
    }
    // A pixel of a walk or a platform, seen from above: flagstones.
    void top_px(Pic& p, int x, int y, int light) const {
        const int row = floor_div(y, 12), ly = floor_mod(y, 12);
        const int off = static_cast<int>(hash3(b.seed, row, 17) % 18);
        const int col = floor_div(x + off, 18), lx = floor_mod(x + off, 18);
        if (ly == 11 || lx == 17) {
            p.put(x, y, joint, 4 + light);
            return;
        }
        const uint64_t r = hash3(b.seed, row * 1013 + col, 21);
        int tone = 6 + light + ((r & 3) == 0 ? -1 : ((r & 3) == 1 ? 1 : 0)) - 1;
        if (ly == 0) tone += 1;
        p.put(x, y, (r >> 4) % 9 == 0 ? pale : static_cast<uint8_t>(kStone), tone);  // the walks are of stone, also on a wall of brick
    }
};

// A merlon: a block of masonry standing on a walk, w wide and kMerlon high,
// its foot on screen row y (the edge of the walk it stands on), x0 its left.
// Its top shows above its front.
void merlon(Pic& p, const Mason& m, int x0, int w, int y, int light) {
    for (int k = 0; k < kMerlon; ++k)
        for (int u = 0; u < w; ++u) {
            int tone = 5 + light;
            if (u == 0) tone += 1;
            if (u == w - 1) tone -= 2;
            if (k == 0) tone -= 1;
            p.put(x0 + u, y - 1 - k, m.brick ? m.face : m.face, tone);
        }
    for (int u = 0; u < w; ++u) p.put(x0 + u, y - 1 - kMerlon, m.pale, 7 + std::min(light, 0));  // the coping, in the light
}

// A square tower: its ground at [gx0, gx0 + kTower) x [gy0, gy0 + kTower),
// standing Ht high; its top (battlements or a pyramid of slate) and its south
// face, with arrow slits.
void tower(Pic& p, const Mason& m, const Ring& r, int gx0, int gy0, bool slate, bool snowy, int weather) {
    const int top = gy0 - r.Ht, front = gy0 + kTower - r.Ht;  // screen rows: the top surface, the top of the face
    // the face
    for (int y = front; y < gy0 + kTower; ++y)
        for (int x = gx0; x < gx0 + kTower; ++x) {
            const int v = gy0 + kTower - 1 - y;
            m.face_px(p, x, y, x - gx0, v, -1);
            if (x == gx0) p.shade(x, y, 1);
            if (x == gx0 + kTower - 1) p.shade(x, y, -2);
        }
    // a string course under the top, and the slits
    for (int x = gx0; x < gx0 + kTower; ++x) {
        p.put(x, front + 6, m.pale, 6);
        p.put(x, front + 7, m.pale, 4);
        p.put(x, front + 8, m.joint, 2);
    }
    for (const int sx : {gx0 + kTower / 2 - 1, gx0 + kTower / 4 - 1, gx0 + 3 * kTower / 4 - 1})
        for (const int sy : {front + 24, front + 64}) {
            if (sy + 12 > gy0 + kTower - 12) continue;
            if (sx != gx0 + kTower / 2 - 1 && sy != front + 24) continue;
            for (int k = 0; k < 12; ++k) {
                p.put(sx, sy + k, m.joint, k < 2 ? 1 : 0);
                p.put(sx + 1, sy + k, m.joint, 1);
            }
            p.put(sx - 1, sy - 1, m.pale, 6), p.put(sx, sy - 1, m.pale, 6), p.put(sx + 1, sy - 1, m.pale, 6), p.put(sx + 2, sy - 1, m.pale, 5);
        }
    if (slate) {
        // a pyramid of slate: four slopes to a point above the middle; the
        // eaves overhang the walls by two pixels
        const int cx = gx0 + kTower / 2, ex0 = gx0 - 2, ex1 = gx0 + kTower + 2, ey0 = top - 2, ey1 = front + 2, apex = top - 34;
        for (int y = apex; y < ey1; ++y)
            for (int x = ex0; x < ex1; ++x) {
                // which slope: the front one below the lines from the apex to the front corners, the sides beside them
                const double t = static_cast<double>(y - apex) / std::max(1, ey1 - apex);
                const double half = t * (ex1 - ex0) / 2.0;
                if (std::abs(x + 0.5 - cx) > half) continue;
                const double back = (ey0 - apex) * (std::abs(x + 0.5 - cx) / ((ex1 - ex0) / 2.0));
                if (y < apex + back) continue;
                const bool front_slope = y - apex > (std::abs(x + 0.5 - cx) / ((ex1 - ex0) / 2.0)) * (ey1 - apex) - 4;
                const int course = (ey1 - 1 - y) / 6, rr = 5 - (ey1 - 1 - y) % 6;
                int tone = rr == 0 ? 3 : (rr == 5 ? 6 : 5);
                if (!front_slope) tone += x < cx ? 1 : -2;
                if (snowy) {
                    p.put(x, y, x < cx || front_slope ? kSnow : kSnowShade, rr == 0 ? 6 : 7);
                    continue;
                }
                const uint64_t q = hash3(m.b.seed, course, (x + course * 5) / 10);
                p.put(x, y, kSlate, tone - (q % 7 == 0 ? 1 : 0));
            }
        // the hips
        line(cx, apex, ex0, ey1 - 1, [&](int x, int y) { p.put(x, y, kSlate, 7); });
        line(cx - 1, apex, ex1 - 1, ey1 - 1, [&](int x, int y) { p.put(x, y, kSlateDark, 2); });
        for (int x = ex0; x < ex1; ++x) p.put(x, ey1, kSlateDark, 1);  // the eaves
        p.put(cx - 1, apex - 1, m.pale, 7), p.put(cx, apex - 1, m.pale, 6), p.put(cx - 1, apex - 2, m.pale, 6);  // a finial
    } else {
        for (int y = top; y < front; ++y)
            for (int x = gx0; x < gx0 + kTower; ++x) {
                if (snowy) p.put(x, y, kSnow, 7 - ((x + y) % 9 == 0 ? 1 : 0));
                else m.top_px(p, x, y, 0);
            }
        // battlements round the top: along the back, the sides, and the front
        for (int x = gx0; x + 8 <= gx0 + kTower; x += 16) merlon(p, m, x, 8, top + 3, 0);
        for (int y = top + 3; y < front; y += 16) {
            for (int k = 0; k < kMerlon; ++k) p.put(gx0, y - k, m.face, 6), p.put(gx0 + 1, y - k, m.face, 5), p.put(gx0 + 2, y - k, m.face, 4);
            for (int k = 0; k < kMerlon; ++k) p.put(gx0 + kTower - 3, y - k, m.face, 4), p.put(gx0 + kTower - 2, y - k, m.face, 3), p.put(gx0 + kTower - 1, y - k, m.face, 2);
        }
        for (int x = gx0; x + 8 <= gx0 + kTower; x += 16) {
            if (weather >= 2 && hash3(m.b.seed, x, gy0) % 5 == 0) continue;  // a merlon fallen
            merlon(p, m, x, 8, front, -1);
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

std::string refuse_rampart(const Building& b) {
    const Ring r = ring_of(b);
    if (r.cy1 - r.cy0 < 96) return "its court would be " + std::to_string(std::max(0, r.cy1 - r.cy0) / 32) + " tiles high; a rampart of this height needs " +
                                   std::to_string((2 * kThick + 2 * r.Hf + 96 + 31) / 32) + " tiles of height at least";
    return "";
}

std::vector<Box> rampart_ground(const Building& b) {
    const Ring r = ring_of(b);
    const int north = (r.cy0 + 31) / 32, south = r.cy1 / 32, side = (kThick + 31) / 32;
    return {{0, 0, b.w, north}, {0, south, b.w, b.h}, {0, north, side, south}, {b.w - side, north, b.w, south}};
}

std::vector<BuildingOpening> rampart_openings(const Building& b) {
    const Ring r = ring_of(b);
    return {{true, r.W / 2 - kGate / 2, r.H - kGateHigh, r.W / 2 + kGate / 2, r.H}};
}

bool rampart_moves(const Building&) { return false; }

// ------------------------------------------------------------------ draw --

void draw_rampart(Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    (void)frame;
    const Ring r = ring_of(s);
    const int W = r.W, H = r.H, Hf = r.Hf;
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";
    const Mason m{s, s.wall == 1 ? kBrick : kStone, kStonePale, s.wall == 1 ? kMortar : kJoint, s.wall == 1};
    const bool slate = s.roof == 1;
    TorusLayout L(W, H, s.seed);
    const Grid damp = L.blobs(1, life_rule("B4678/S35678"), 0.45, 30);
    const auto walk = [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                if (snowy) p.put(x, y, kSnow, 7 - ((x * 3 + y) % 11 == 0 ? 1 : 0));
                else m.top_px(p, x, y, 0);
            }
    };
    // moss and stains on a face where the damp stays: low down, where the weather has had years
    const auto weathered_face = [&](int x0, int y0, int x1, int y1) {
        if (weather == 0) return;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const int up = y1 - 1 - y;
                if (!damp.get(floor_mod(x, W), floor_mod(y, H))) continue;
                if (up < (weather == 1 ? 6 : 14)) p.put(x, y, kMoss, (x + y) % 5 == 0 ? 4 : (up == (weather == 1 ? 5 : 13) ? 6 : 5));
                else if (weather == 2 && (x % 11 == 3 || x % 17 == 5) && up < Hf - 12) p.shade(x, y, -1);  // streaks
            }
    };
    if (part != 2) {
        // ---- the far side: the north wall's walk and the face it turns to the court
        const int t = r.top;
        walk(0, t, W, t + kThick);
        for (int x = 4; x + 8 <= W; x += 16) merlon(p, m, x, 8, t + 4, 0);  // the battlements on its outer edge
        for (int y = t + kThick; y < r.cy0; ++y)
            for (int x = r.cx0; x < r.cx1; ++x) m.face_px(p, x, y, x, r.cy0 - 1 - y, -1);
        for (int x = r.cx0; x < r.cx1; ++x) p.put(x, t + kThick, m.pale, 6), p.put(x, t + kThick + 1, m.joint, 2);  // the edge of the walk
        weathered_face(r.cx0, t + kThick, r.cx1, r.cy0);
        // ---- the side walls: their walks, battlements on their outer edges
        for (const bool east : {false, true}) {
            const int x0 = east ? W - kThick : 0;
            walk(x0, t + kThick, x0 + kThick, r.cy1);
            for (int y = t + kThick + 12; y < r.cy1; y += 16)
                for (int k = 0; k < kMerlon; ++k)
                    for (int u = 0; u < 4; ++u) {
                        const int x = east ? W - 4 + u : u;
                        p.put(x, y - k, m.face, u == 0 ? 6 : (u == 3 ? 3 : 5));
                    }
            // the inner edge drops to the court
            for (int y = t + kThick; y < r.cy1; ++y) p.put(east ? x0 : x0 + kThick - 1, y, m.joint, east ? 5 : 2);
        }
        // ---- the corner towers behind
        tower(p, m, r, 0, r.G0 - 24, slate, snowy, weather);
        tower(p, m, r, W - kTower, r.G0 - 24, slate, snowy, weather);
        if (part == 1) {
            cast_shadow(p, W, H);
            return;
        }
    }
    // ---- the near side: the south wall, its walk and its face, the gate
    const int walk_top = H - kThick - Hf, face_top = H - Hf;
    walk(0, walk_top, W, face_top);
    for (int y = face_top; y < H; ++y)
        for (int x = 0; x < W; ++x) m.face_px(p, x, y, x, H - 1 - y, -1);
    for (int x = 0; x < W; ++x) {  // a string course under the walk, and a batter at the foot
        p.put(x, face_top, m.pale, 7);
        p.put(x, face_top + 1, m.pale, 5);
        p.put(x, face_top + 2, m.joint, 2);
        for (int k = 0; k < 6; ++k) p.put(x, H - 6 + k, m.pale, k == 0 ? 6 : 4);
    }
    weathered_face(0, face_top, W, H);
    for (int x = 4; x + 8 <= W; x += 16) {
        if (x + 8 > r.gate_x0 && x < r.gate_x1) continue;
        if (weather >= 2 && hash3(s.seed, x, 1) % 7 == 0) continue;
        merlon(p, m, x, 8, face_top, 0);
    }
    // the gatehouse: two towers that stand 24 pixels above the wall, the gateway between them
    {
        const int g0 = r.gate_x0, g1 = r.gate_x1, gtop = face_top - 24;
        for (int y = gtop - kThick + 8; y < gtop; ++y)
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
        for (int x = g0; x + 8 <= g1; x += 12) merlon(p, m, x, 8, gtop, 0);
        // the gateway: an arch, dark inside, the portcullis drawn up into it
        const int gx = W / 2, half = kGate / 2, spring = H - kGateHigh + half;
        for (int y = H - kGateHigh - 6; y < H; ++y)
            for (int x = gx - half - 6; x < gx + half + 6; ++x) {
                const double dx = x + 0.5 - gx, dy = y + 0.5 - spring;
                const bool inside = std::abs(dx) < half && (y >= spring || dx * dx + dy * dy < half * half);
                const bool ring = !inside && std::abs(dx) < half + 6 && (y >= spring ? std::abs(dx) < half + 4 : dx * dx + dy * dy < (half + 6) * (half + 6));
                if (inside) {
                    const int deep = y - (H - kGateHigh);
                    int tone = deep < 10 ? 0 : 1;
                    const int bar_x = floor_mod(x - gx + 3, 7), bar_y = floor_mod(y - (H - kGateHigh), 8);
                    if (y < spring + 6 && (bar_x == 0 || bar_y == 0)) {
                        p.put(x, y, kIron, bar_x == 0 && bar_y == 0 ? 5 : 3);  // the portcullis
                        if (y == spring + 5 && bar_x == 0) p.put(x, y + 1, kIron, 6);  // its spikes
                        continue;
                    }
                    p.put(x, y, m.joint, tone);
                } else if (ring) {
                    // the voussoirs: stones that run out from the middle of the arch
                    const double a = std::atan2(dy, dx);
                    const int stone = static_cast<int>(std::floor((a + 3.1416) / 0.26));
                    const bool joint = y < spring && std::abs(std::fmod(a + 3.1416, 0.26)) < 0.05;
                    p.put(x, y, joint ? m.joint : m.pale, joint ? 3 : (dx < 0 ? 6 : 5) - (stone % 3 == 0 ? 1 : 0));
                }
            }
        // banners down the fronts of the two towers
        const uint8_t cloth = static_cast<uint8_t>(kGreen + (s.paint == 0 ? 2 : (s.paint == 1 ? 1 : (s.paint == 2 ? 0 : 3))));
        for (const int bx : {g0 + 6, g1 - 16})
            for (int y = gtop + 10; y < gtop + 40; ++y)
                for (int x = bx; x < bx + 10; ++x) {
                    const int u = x - bx, v = y - (gtop + 10);
                    if (v > 24 && std::abs(u * 2 - 9) < (v - 24) * 2 - 1) continue;  // the swallowtail
                    int tone = u == 0 ? 6 : (u == 9 ? 3 : 5);
                    if (v == 0) tone = 7;
                    const bool chevron = std::abs(u * 2 - 9) + 2 * (v - 8) >= 0 && std::abs(u * 2 - 9) + 2 * (v - 8) < 4;
                    p.put(x, y, chevron ? static_cast<uint8_t>(kOchre) : cloth, chevron ? tone + 1 : tone);
                }
    }
    // ---- the corner towers in front
    tower(p, m, r, 0, H - kTower, slate, snowy, weather);
    tower(p, m, r, W - kTower, H - kTower, slate, snowy, weather);
    // the shadow; the court inside keeps the shadow of the wall to its west
    cast_shadow(p, W, H);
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
