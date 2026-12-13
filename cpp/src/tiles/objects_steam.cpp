// Tile generator: the objects of steam (see objects.hpp): boilers, tanks and
// engines; and the parts that they and the generated machines share: metals
// and paint in the weather, grime, rows of rivets, spoked wheels, steam.
//
// Sizes are those of the town, a metre a tile's width (32 pixels on tiles of
// 32; a tile is two metres back, as what stands is seen with its tops at a
// half): a boiler's drum 0.75 to 1.5 m across, its stack 2.5 to 3.4 m high; a
// tank up to 4 m to the top of its railing; a flywheel 1.1 to 1.7 m across. Every
// round thing that faces the viewer stands alone: one valve on a boiler, one
// flywheel on an engine, its crank pin on a spoke.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"

namespace spritegen::tiles::building_detail {

namespace {

int cell(double v) { return static_cast<int>(std::floor(v)); }

// The flame behind the door of a fire, in the loop: a tone more or less in some frames.
const int kGlow[kSmokeFrames] = {0, 1, 0, -1, 0, 1, 1, 0};

}  // namespace

// ============================================================ the parts ==

Paint metal_at(Metal m, const Surf& f, uint64_t id, const Look& look, int extra) {
    int tone = f.band + extra;
    if (sheen(f.n) > 0.975) tone = std::max(tone + 2, 7);
    const int grain = look.tile <= 16 ? 2 : 3;
    const int64_t pu = floor_div(cell(f.u) + 512, grain), pv = floor_div(cell(f.v) + 512, grain);
    switch (m) {
        case Metal::iron:
        case Metal::steel: {
            // rust in patches, more where the metal is turned from the light and the wet stays
            const bool low = f.band <= 4;
            const uint64_t every = look.weather >= 2 ? (low ? 5 : 10) : (low ? 14 : 28);
            if (look.weather >= 1 && hash3(id, pu, pv) % every == 0) return Paint{kRust, tone - 1};
            return Paint{m == Metal::steel ? static_cast<uint8_t>(kSteel) : static_cast<uint8_t>(kIron), tone};
        }
        case Metal::copper:
            // brown with the years, and green along what faces up
            if (look.weather >= 2 && f.n.z > 0.5 && hash3(id, pu, pv) % 3 != 0) return Paint{kVerdigris, tone - 1};
            if (look.weather >= 1 && hash3(id + 1, pu, pv) % (look.weather >= 2 ? 2 : 4) == 0) return Paint{kCopperBrown, tone};
            return Paint{kCopper, tone};
        case Metal::brass:
            return Paint{kBrass, tone - (look.weather >= 2 && hash3(id + 2, pu, pv) % 2 == 0 ? 1 : 0)};
    }
    return Paint{kIron, tone};
}

Paint paint_at(uint8_t coat, Metal under, const Surf& f, uint64_t id, const Look& look, int extra) {
    if (look.weather >= 1 && f.face != Face::top) {
        // where the paint has flaked from a side: patches of a few pixels, few when worn, more when old (not on what
        // faces up, where a dark patch would read as a hole)
        const int grain = look.tile <= 16 ? 2 : 3;
        const uint64_t h = hash3(id ^ 0x5ca1ab1eull, floor_div(cell(f.u) + 1024, grain), floor_div(cell(f.v) + 1024, grain));
        if (h % (look.weather >= 2 ? 9 : 31) == 0) return metal_at(under, f, id, look, extra - 1);
    }
    return Paint{coat, f.band + extra};
}

bool grimy(const Scale& S, double up, double u, uint64_t id, const Look& look) {
    if (look.weather < 1 || up >= S.d(look.weather >= 2 ? 6.0 : 3.0)) return false;
    return hash3(id ^ 0x9e1ull, cell(u) + 4096, cell(up)) % (look.weather >= 2 ? 2 : 4) == 0;
}

int drum_tone(const Surf& f) {
    // n . the way to the light of the tones, as light_band takes it, in more steps
    const V3 l = tone_light();
    const double b = f.n.x * l.x + f.n.y * l.y + f.n.z * l.z;
    return b >= 0.80 ? 7 : b >= 0.50 ? 6 : b >= 0.15 ? 5 : b >= -0.25 ? 4 : b >= -0.55 ? 3 : 2;
}

bool drum_shine(const Surf& f) {
    // half way between the light and the viewer, across the drum: 18 degrees off its top toward the south
    if (f.n.z <= 0) return false;
    const double a = detmath::atan2_turns(f.n.y, f.n.z) * 360.0;
    return a >= 14.0 && a <= 21.0;
}

Surf on_drum(const Surf& f) {
    Surf g = f;
    g.band = drum_tone(f) + (drum_shine(f) ? 1 : 0);
    return g;
}

bool rivet_at(const Scale& S, double along, double pitch) {
    if (S.small()) return false;
    const int p = std::max(2, static_cast<int>(std::lround(pitch)));
    return floor_mod(cell(along) + 4096, p) == p / 2;
}

int spoked_wheel(Solids& so, V3 c, double R, double t, int spokes, double turn, double rim, double spoke, const Skin& metal) {
    // the directions of the spokes on the face, clockwise on the screen from the top: east is +x, up is +z
    std::vector<std::pair<double, double>> ways;
    for (int k = 0; k < spokes; ++k) {
        double s = 0, co = 1;
        detmath::sincos_sym(turn + static_cast<double>(k) / spokes, s, co);
        ways.push_back({s, co});
    }
    const auto solid = [=](double u, double v) {
        const double d2 = u * u + v * v;
        if (d2 > R * R) return false;
        if (d2 >= (R - rim) * (R - rim)) return true;
        for (const auto& [dx, dz] : ways) {
            const double along = u * dx + v * dz, off = std::fabs(u * dz - v * dx);
            if (along > -0.5 * spoke && off <= 0.5 * spoke) return true;
        }
        return false;
    };
    const int id = so.lying(V3{c.x, c.y - t, c.z}, V3{c.x, c.y, c.z}, R, [=](const Surf& f) -> Paint {
        if (f.face != Face::south) return metal(f);  // the round side of the rim, seen over its top
        if (!solid(f.u, f.v)) return Paint{kAir, 0};   // open between the spokes
        Paint p = metal(f);
        // the rim, thicker, catches the light; but not on a wheel so small that its spokes do not show as lines, where a
        // middle of another tone than the ring round it would be a dot
        if (R - rim >= 2.5 && f.u * f.u + f.v * f.v >= (R - rim) * (R - rim)) p.tone += 1;
        return p;
    });
    so.open(id, [=](const V3& q) { return !solid(q.x - c.x, q.z - c.z); });
    return id;
}

void steam(const Scale& S, Pic& p, V3 mouth, int frame, const Solids& so) {
    // two puffs in flight, half a loop apart, the second smaller than the first (so that every frame of the loop is
    // another): each is let off at the mouth, rises, swells, drifts east with the wind as the smoke does, and thins
    // out; at the end of the loop it is gone and the next takes its place. A puff is a round cloud on the screen over
    // the mouth: its middle stands in the upright plane through the mouth that faces the south, its front bulges toward
    // the viewer as a ball does, and where a solid stands nearer than it (a stack, the valve it rises from) the puff is
    // behind it
    const Projection& V = so.view();
    const double fx = mouth.x, fy = V.row(mouth), gy = mouth.y;
    // the depth of the point of that plane that a pixel of row y shows, at column x; and what a bulge of so many pixels
    // toward the viewer adds to it (along the ray of the pixel)
    const auto plane_depth = [&](int x, int y) {
        const V3 foot{x + 0.5, gy, 0};
        return V.depth(V3{foot.x, gy, V.height_of_rows(V.row(foot) - (y + 0.5))});
    };
    const double per_pixel = std::sqrt(V.ray().y * V.ray().y + V.ray().z * V.ray().z);
    for (int k = 0; k < 2; ++k) {
        const int age = floor_mod(frame - k * (kSmokeFrames / 2), kSmokeFrames);
        if (age >= kSmokeFrames - 1) continue;
        const double size = k == 0 ? 1.0 : 0.75;
        const double r = S.d((2.4 + 1.2 * age) * size), rise = S.d(2.5 + 5.0 * age * size), drift = S.d(1.4 * age);
        const double cx = fx + drift, cy = fy - rise;
        // a cloud of three lobes: the main one, one up and to the west, one to the east and lower
        const double lobes[3][3] = {{cx, cy, r}, {cx - 0.55 * r, cy - 0.45 * r, 0.72 * r}, {cx + 0.6 * r, cy + 0.15 * r, 0.62 * r}};
        const auto in = [&](int x, int y) {
            for (const auto& l : lobes) {
                const double dx = x + 0.5 - l[0], dy = y + 0.5 - l[1];
                if (dx * dx + dy * dy <= l[2] * l[2]) return true;
            }
            return false;
        };
        // how far the cloud bulges toward the viewer at a pixel: as far as the lobe that bulges most there
        const auto bulge = [&](int x, int y) {
            double most = 0;
            for (const auto& l : lobes) {
                const double dx = x + 0.5 - l[0], dy = y + 0.5 - l[1], d2 = l[2] * l[2] - dx * dx - dy * dy;
                if (d2 > 0) most = std::max(most, std::sqrt(d2));
            }
            return most;
        };
        const bool thin = age >= kSmokeFrames - 3;
        const int x0 = cell(cx - 1.7 * r) - 1, x1 = cell(cx + 1.7 * r) + 1, y0 = cell(cy - 1.7 * r) - 1, y1 = cell(cy + 1.7 * r) + 1;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                if (!in(x, y)) continue;
                // the depth of the cloud's front here: the point of the plane of the mouth that the pixel shows, brought
                // nearer by the bulge
                if (so.depth(x, y) > plane_depth(x, y) + per_pixel * bulge(x, y)) continue;
                const bool lit = !in(x - 1, y) || !in(x, y - 1), dark = !in(x + 1, y) || !in(x, y + 1);
                int tone = lit && !dark ? 7 : (dark && !lit ? 4 : 6);
                if (thin) tone -= 1;
                p.put(x, y, thin ? kSmokeThin : kSmoke, tone);
            }
    }
}

namespace {

// =============================================================== boiler ==

// Where the parts of a boiler stand, in pixels of its rectangle on tiles of S.T pixels.
struct BoilerPlan {
    bool deep = false, west = true;
    double X = 0, Y = 0;
    double R = 0, cy = 0, dz = 0;              // the drum: its radius, its axis on the ground and its height
    double dx0 = 0, dx1 = 0;                   // its ends
    double fx0 = 0, fx1 = 0, fy0 = 0, fy1 = 0, fz = 0;  // the firebox
    double box0 = 0, box1 = 0;                 // the smokebox, at the end of the stack
    double sx = 0, sr = 0, top = 0, crown = 0, crown_h = 0, flue = 0;  // the stack
    double domex = 0, domer = 0, domez = 0, domeh = 0;               // the steam dome
    double vx = 0, vr = 0, vtop = 0, lever = 0;                      // the safety valve and its lever
    double wx = 0, wy = 0, wz = 0, wr = 0;                           // the valve with a hand wheel, on the drum's front
    double px0 = 0, px1 = 0, pz0 = 0, pz1 = 0, py = 0;               // the panel of meters
    int meters = 1;
    double door0 = 0, door1 = 0, doorz0 = 0, doorz1 = 0;             // the door of the fire
};

BoilerPlan boiler_plan(const Scale& S, const Building& b) {
    BoilerPlan q;
    q.deep = b.storeys == 1;  // the large drum (on a tile two metres back, as deep as its firebox needs)
    q.west = b.shape != 1;
    q.X = S.T * b.w;
    q.Y = S.T * b.h;
    q.R = S.d(q.deep ? 24.0 : 12.0);
    q.fy1 = q.Y - S.d(1.5);
    q.cy = q.fy1 - S.d(4.0) - q.R;
    q.fy0 = q.cy - q.R + S.d(2.0);
    q.fz = S.d(q.deep ? 17.0 : 13.0);
    q.dz = q.fz + 0.55 * q.R;
    q.fx0 = S.d(3.0);
    q.fx1 = q.X - S.d(3.0);
    q.dx0 = q.fx0 + S.d(2.0);
    q.dx1 = q.fx1 - S.d(2.0);
    const double L = q.dx1 - q.dx0;
    // along the drum from the end of the fire (`at` of its length) toward the stack
    const auto at = [&](double k) { return q.west ? q.dx0 + k * L : q.dx1 - k * L; };
    const double box = S.d(q.deep ? 13.0 : 10.0);
    q.box0 = q.west ? q.dx1 - box : q.dx0;
    q.box1 = q.west ? q.dx1 : q.dx0 + box;
    q.sr = S.d(q.deep ? 6.5 : 4.5);
    q.sx = q.west ? q.dx1 - box / 2 : q.dx0 + box / 2;
    q.top = S.d(q.deep ? 104.0 : 80.0);
    q.crown = q.sr + S.d(1.5);
    q.crown_h = S.d(3.0);
    q.flue = q.sr - S.d(1.5);
    q.domer = S.d(q.deep ? 7.0 : 4.5);
    q.domex = at(0.47);
    q.domez = q.dz + 0.8 * q.R;
    q.domeh = S.d(q.deep ? 5.0 : 3.5);  // its cap, over its round side
    q.vr = S.d(1.8);
    q.vx = at(0.2);
    q.vtop = q.dz + q.R + S.d(4.5);
    q.lever = S.d(q.deep ? 10.0 : 7.0);
    q.wr = S.d(q.deep ? 5.0 : 4.0);
    q.wx = at(0.7);
    q.wz = q.dz;
    q.wy = q.cy + q.R + S.d(3.0);
    // the panel of meters above the door, on the drum's front: three meters, or one where three would not read
    q.meters = S.small() ? 1 : 3;
    const double mw = S.pick(4.0, 4.0, 5.0), gap = S.pick(1.0, 1.0, 1.0);
    const double pw = q.meters * mw + (q.meters + 1) * gap;
    const double pmid = at(0.12) + (q.west ? 0.5 : -0.5) * pw;
    q.px0 = std::floor(pmid - pw / 2);
    q.px1 = q.px0 + pw;
    q.pz0 = q.dz - S.d(q.deep ? 6.0 : 3.0);
    q.pz1 = q.pz0 + S.pick(4.0, 6.0, 7.0) + (q.deep ? S.d(2.0) : 0.0);
    q.py = q.cy + q.R + S.d(1.0);
    // the door of the fire, near its end of the firebox
    const double dw = q.deep ? S.pick(6.0, 9.0, 12.0) : S.pick(5.0, 7.0, 9.0);
    q.door0 = q.west ? q.fx0 + S.d(4.0) : q.fx1 - S.d(4.0) - dw;
    q.door1 = q.door0 + dw;
    q.doorz0 = S.pick(1.0, 2.0, 2.5);
    q.doorz1 = q.doorz0 + (q.deep ? S.pick(5.0, 7.0, 9.0) : S.pick(4.0, 5.5, 7.0));
    return q;
}

void settle_boiler(Building& b, FeatureRng& rng) {
    const int make = rng.chance(0.4) ? 1 : 0;
    if (b.wall < 0) b.wall = make;
    const int stack = rng.chance(0.5) ? 1 : 0;
    if (b.roof < 0) b.roof = stack;
    const int fire = rng.chance(0.5) ? 1 : 0;
    if (b.shape < 0) b.shape = fire;
    const int size = rng.chance(0.5) ? 1 : 0;
    if (b.storeys < 0) b.storeys = size;
}

void draw_boiler(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const BoilerPlan q = boiler_plan(S, b);
    const uint64_t id = b.seed;
    const bool lagged = b.wall == 1, brick_stack = b.roof == 1;
    const auto iron = [=](const Surf& f) { return metal_at(Metal::iron, f, id, look); };
    const auto snow_on = [&](const Surf& f) { return look.snowy && f.n.z > 0.72; };
    // ---- the firebox: brick in courses, a coping of stone, the door of the fire near one end
    const int course = S.pick(3, 4, 4), brick = S.pick(4, 6, 8), coping = S.pick(1, 2, 2);
    const double fh = q.fz;
    so.box(V3{q.fx0, q.fy0, 0}, V3{q.fx1, q.fy1, q.fz}, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) {
            if (look.snowy) return Paint{kSnow, 7};
            return Paint{kStonePale, 6};
        }
        const double u = f.p.x, v = f.v;
        if (v >= fh - coping) return Paint{kStonePale, f.band + 1};
        // the door: an iron frame, and slots in it; at dusk the fire glows through them
        if (u >= q.door0 && u < q.door1 && v >= q.doorz0 && v < q.doorz1) {
            const int du = cell(u - q.door0), dv = cell(v - q.doorz0), n = cell(q.door1 - q.door0), m = cell(q.doorz1 - q.doorz0);
            if (du == 0 || du == n - 1 || dv == 0 || dv == m - 1) return metal_at(Metal::iron, f, id, look, -1);
            const bool slot = S.small() ? (du >= 1 && du <= n - 2 && dv >= 1 && dv <= m - 2) : (floor_mod(dv, S.pick(2, 2, 3)) == 1 && du >= 2 && du <= n - 3);
            if (slot) {
                if (look.dusk) return Paint{kLamp, std::clamp(7 + kGlow[look.frame] - (dv > m / 2 ? 1 : 0), 0, 8)};
                return Paint{kSoot, 2};
            }
            if (du == n - 3 && dv == m / 2 && !S.small()) return metal_at(Metal::iron, f, id, look, 2);  // its latch
            return metal_at(Metal::iron, f, id, look);
        }
        const int iv = cell(v), c = iv / course;
        if (floor_mod(iv, course) == course - 1) return Paint{kMortar, f.band};
        const int uu = cell(u) + (c % 2) * (brick / 2);
        if (floor_mod(uu, brick) == brick - 1) return Paint{kMortar, f.band - 1};
        // soot over the door, grime at the foot with the years
        if (u >= q.door0 - 1 && u < q.door1 + 1 && v >= q.doorz1 && v < q.doorz1 + S.d(4.0) && hash3(id, cell(u), iv) % 3 == 0) return Paint{kSoot, 3};
        if (grimy(S, v, u, id, look)) return Paint{kGrime, 4};
        return Paint{kBrick, f.band - (hash3(id, floor_div(uu, brick), c) % 4 == 0 ? 1 : 0)};
    });
    // ---- the drum: riveted plates of iron, or lagged with boards bound with brass; the smokebox at the end of the
    // stack, dark; a seam along its top
    const int plate = S.px(q.deep ? 20 : 16), board = S.pick(2, 3, 3), band = S.px(q.deep ? 22 : 18);
    const double pitch = S.pick(3.0, 3.0, 4.0), top_seam = S.d(4.0);
    // what runs along the drum (the joints of its boards, a seam) and the rows of rivets round it are laid in rows of the
    // screen down from the row of its top line, as they show: the top of the drum shows foreshortened, and a line of a
    // pixel of its surface there would fall between the rows
    const Projection& V = so.view();
    const int top_row = cell(V.row(V3{0, q.cy, q.dz + q.R}));
    double sn = 0, cs = 1;
    detmath::sincos_sym(top_seam / q.R / detmath::kTau, sn, cs);
    const int seam_row = cell(V.row(V3{0, q.cy + q.R * sn, q.dz + q.R * cs}));  // the seam along its top, top_seam round from it
    so.lying(V3{q.dx0, q.cy, q.dz}, V3{q.dx1, q.cy, q.dz}, q.R, [=](const Surf& s) -> Paint {
        if (snow_on(s)) return Paint{kSnow, s.n.z > 0.9 ? 8 : 7};
        const Surf f = on_drum(s);
        const double x = f.p.x;
        const int dn = f.sy - top_row;  // rows of the screen down from its top line
        if (x >= q.box0 && x < q.box1) {
            // the smokebox, its ring of rivets where it meets the drum
            const bool ring = std::fabs(x - (q.west ? q.box0 : q.box1)) < 1.0;
            if (ring && rivet_at(S, dn, pitch)) return metal_at(Metal::steel, f, id, look, 1);
            return metal_at(Metal::iron, f, id, look, -1);
        }
        const int along = cell(x - q.dx0);
        if (lagged) {
            // boards along the drum, their joints level lines round it; bands of brass across them
            if (floor_mod(along + band / 2, band) < S.pick(1, 1, 2)) return metal_at(Metal::brass, f, id, look, 1);
            const uint8_t wood = wood_of(look);
            if (floor_mod(dn, board) == board - 1) return Paint{wood, f.band - 2};
            return Paint{wood, f.band - (hash3(id, floor_div(dn + 256, board), 3) % 3 == 0 ? 1 : 0)};
        }
        // plates: a lap where two meet, lit, and a row of rivets beside it
        const int k = floor_mod(along, plate);
        if (k == 0) return metal_at(Metal::steel, f, id, look, -1);
        if (k == 1 && rivet_at(S, dn, pitch)) return metal_at(Metal::steel, f, id, look, 1);
        if (f.sy == seam_row && !S.small()) return metal_at(Metal::steel, f, id, look, -1);
        if (f.sy == seam_row + 1 && rivet_at(S, x, pitch)) return metal_at(Metal::steel, f, id, look, 1);
        return metal_at(Metal::steel, f, id, look);
    });
    // ---- the stack, on the smokebox: iron in riveted rings, or brick banded with stone as a hall's is; its bands and
    // courses are level rings round it, the front halves of ellipses on the screen
    const double sfoot = q.dz;
    const int ring = S.px(14), sband = S.px(24), stone = S.px(4), scourse = S.px(4), sbrick = S.px(5), bond = S.px(2);
    const auto flue_skin = [=](const Surf& f) {
        if (f.v < S.d(3.0)) return Paint{brick_stack ? static_cast<uint8_t>(kBrick) : static_cast<uint8_t>(kIron), 2};
        return Paint{kSoot, 1};
    };
    so.cylinder(V3{q.sx, q.cy, sfoot}, q.sr, q.top - q.crown_h - sfoot, [=](const Surf& f) -> Paint {
        if (f.face == Face::inside) return flue_skin(f);
        if (f.face != Face::side) return Paint{kSoot, 1};
        const double down = q.top - q.crown_h - f.p.z;
        if (brick_stack) {
            const int dn = cell(down);
            int tone = f.band;
            const int in_band = floor_mod(dn, sband);
            if (in_band >= sband - stone) return Paint{kStonePale, tone + (in_band == sband - stone ? 1 : 0)};
            const int c = floor_div(dn, scourse);
            const int al = cell(f.u) + (c % 2) * bond;
            if (floor_mod(dn, scourse) == scourse - 1 || floor_mod(al, sbrick) == sbrick - 1) tone -= 1;
            if (down < S.d(10.0)) tone -= 1;
            return Paint{kBrick, tone};
        }
        const int dn = cell(down);
        if (floor_mod(dn, ring) == 0) return metal_at(Metal::iron, f, id, look, 1);
        if (floor_mod(dn, ring) == 1 && rivet_at(S, f.u, pitch)) return metal_at(Metal::iron, f, id, look, 2);
        return metal_at(Metal::iron, f, id, look, down < S.d(8.0) ? -1 : 0);
    }, q.flue);
    so.cylinder(V3{q.sx, q.cy, q.top - q.crown_h}, q.crown, q.crown_h, [=](const Surf& f) -> Paint {
        if (f.face == Face::inside) return flue_skin(f);
        if (f.face == Face::side) {
            const int row = cell(q.crown_h - f.v);
            if (brick_stack) return Paint{kStonePale, f.band + (row == 0 ? 2 : 0)};
            return metal_at(Metal::iron, f, id, look, row == 0 ? 2 : 0);
        }
        if (look.snowy) return Paint{kSnow, 7};
        return brick_stack ? Paint{kStonePale, 5} : metal_at(Metal::iron, f, id, look, -1);
    }, q.flue);
    // ---- the steam dome, the safety valve with its lever and weight
    so.cylinder(V3{q.domex, q.cy, q.domez}, q.domer, q.dz + q.R - q.domez + S.d(1.5), [=](const Surf& f) -> Paint { return metal_at(Metal::brass, f, id, look); });
    so.dome(V3{q.domex, q.cy, q.dz + q.R + S.d(1.5)}, q.domer, q.domeh, [=](const Surf& f) -> Paint {
        if (snow_on(f)) return Paint{kSnow, 7};
        return metal_at(Metal::brass, f, id, look);
    });
    const double vfoot = q.dz + 0.85 * q.R;
    so.cylinder(V3{q.vx, q.cy, vfoot}, q.vr, q.vtop - vfoot, [=](const Surf& f) -> Paint {
        if (f.face == Face::top && look.snowy) return Paint{kSnow, 7};
        return metal_at(Metal::brass, f, id, look);
    });
    const double ldir = q.west ? -1.0 : 1.0;  // the lever reaches toward the end of the fire
    const double lz = q.vtop - S.d(1.0);
    so.rod(V3{q.vx, q.cy, lz}, V3{q.vx + ldir * q.lever, q.cy, lz + S.d(1.0)}, S.pick(0.55, 0.7, 0.85), iron);
    const double wt = S.d(2.6);
    so.box(V3{q.vx + ldir * q.lever - wt / 2, q.cy - wt / 2, lz - wt * 0.6}, V3{q.vx + ldir * q.lever + wt / 2, q.cy + wt / 2, lz + wt * 0.4}, iron);
    // ---- the valve on the drum's front: its stem, and a hand wheel of four spokes facing the south
    so.lying(V3{q.wx, q.cy + 0.8 * q.R, q.wz}, V3{q.wx, q.wy - S.d(1.0), q.wz}, S.pick(0.8, 1.0, 1.3), iron);
    spoked_wheel(so, V3{q.wx, q.wy, q.wz}, q.wr, S.d(1.5), 4, 0.0, S.pick(1.0, 1.0, 1.4), S.pick(1.0, 1.0, 1.3), [=](const Surf& f) {
        return paint_at(kRed, Metal::iron, f, id, look, 1);  // a hand wheel painted red
    });
    // ---- the panel of meters: rectangles with a light face and a needle, on a plate of iron
    const int meters = q.meters;
    const double mw = S.pick(4.0, 4.0, 5.0), gap = 1.0, pz0 = q.pz0, pz1 = q.pz1, px0 = q.px0;
    so.box(V3{q.px0, q.py - S.d(3.0), q.pz0}, V3{q.px1, q.py, q.pz1}, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) return look.snowy ? Paint{kSnow, 7} : metal_at(Metal::iron, f, id, look, -1);
        const double u = f.p.x - px0, v = f.p.z - pz0, h = pz1 - pz0;
        for (int k = 0; k < meters; ++k) {
            const double a = gap + k * (mw + gap);
            if (u < a || u >= a + mw || v < 1 || v >= h - 1) continue;
            const int iu = cell(u - a), iv = cell(v - 1), n = cell(mw), m = cell(h - 2);
            if (!S.small() && (iu == 0 || iu == n - 1 || iv == 0 || iv == m - 1)) return Paint{kBrass, 5};  // its bezel
            // the needle: from the foot of the face up to the west or the east, as each meter reads
            const int lean = (hash3(id, k, 11) % 2) ? 1 : -1;
            const int nu = n / 2 + (iv >= m / 2 ? lean : 0);
            if (iu == nu && iv >= (S.small() ? 0 : 1) && iv < m - (S.small() ? 0 : 1)) return Paint{kSoot, 2};
            return Paint{kWhite, iv >= m / 2 ? 7 : 6};
        }
        return metal_at(Metal::iron, f, id, look, -2);
    });
    const int ext = inlets(S, so, b, look);
    finish(so, 0, ext);
    // ---- steam from the safety valve, a pixel over its top: behind what stands nearer than it (the stack, the valve itself)
    steam(S, p, V3{q.vx, q.cy, q.vtop + 1.0}, look.frame, so);
}

int boiler_height(const Scale& S, const Building& b) {
    const BoilerPlan q = boiler_plan(S, b);
    return static_cast<int>(std::ceil(q.top)) + S.px(4);
}

bool always(const Building&, const Look&) { return true; }

std::vector<Round> boiler_rounds(const Scale& S, const Building& b, int) {
    const BoilerPlan q = boiler_plan(S, b);
    const Projection V = object_view(S, b);
    std::vector<Round> out;
    Round w;  // the hand wheel, facing the south: a circle
    w.what = Round::wheel;
    w.x = q.wx, w.y = V.row(V3{q.wx, q.wy, q.wz}), w.r = w.ry = q.wr, w.spokes = 4, w.turn = 0, w.rim = S.pick(1.0, 1.0, 1.4), w.plain = false;
    out.push_back(w);
    Round stack;  // the top of the stack: a level ring, an ellipse
    stack.what = Round::top;
    stack.x = q.sx, stack.y = V.row(V3{q.sx, q.cy, q.top}), stack.r = q.crown, stack.ry = V.rows_back(q.crown), stack.plain = false;  // its flue: alone, it is no pair
    out.push_back(stack);
    Round dome;
    dome.what = Round::top;
    dome.x = q.domex, dome.y = V.row(V3{q.domex, q.cy, q.dz + q.R + S.d(1.5) + q.domeh}), dome.r = q.domer, dome.ry = V.rows_back(q.domer), dome.plain = true;
    out.push_back(dome);
    return out;
}

// ================================================================= tank ==

struct TankPlan {
    double cx = 0, cy = 0, R = 0;
    double legs = 0, wall = 0, rail = 0, roof = 0, total = 0;  // heights: the top of the legs, of the wall, of the railing
    double ly = 0, lx0 = 0, lx1 = 0;                           // the ladder
    double leg = 0;                                            // where the legs stand, from the axis, each way
};

TankPlan tank_plan(const Scale& S, const Building& b) {
    TankPlan q;
    const int metres = std::clamp(b.storeys, 0, 2) + 2;
    const int across = std::min(b.w, 2 * b.h);  // the smaller side of its ground, in metres (a tile is two metres back)
    q.cx = S.T * b.w * 0.5;
    q.R = S.d(13.5 * across);
    q.cy = S.T * b.h - S.d(2.5) - S.d(4.0) - q.R;
    q.total = S.d(32.0 * metres);
    q.rail = S.d(17.0);
    q.legs = std::floor(q.total * 0.34);
    q.wall = q.total - q.rail;
    q.roof = b.roof == 0 ? 0.0 : std::min(q.R * (b.roof == 1 ? 0.45 : 0.4), q.rail * 0.85);
    q.ly = q.cy + q.R + S.d(2.5);
    q.lx0 = q.cx - S.d(4.0);
    q.lx1 = q.cx + S.d(4.0);
    q.leg = 0.51 * q.R;
    return q;
}

void settle_tank(Building& b, FeatureRng& rng) {
    const double pick = rng.uniform();
    if (b.storeys < 0) b.storeys = pick < 0.3 ? 0 : (pick < 0.7 ? 1 : 2);
    const int roof = rng.below(3);
    if (b.roof < 0) b.roof = roof;
    const int paint = rng.below(4);
    if (b.paint < 0) b.paint = paint;
}

void draw_tank(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const Projection& V = so.view();
    const TankPlan q = tank_plan(S, b);
    const uint64_t id = b.seed;
    const uint8_t coat = coat_of(b.paint);
    const auto iron = [=](const Surf& f) { return metal_at(Metal::iron, f, id, look); };
    const double leg_r = S.pick(0.8, 1.15, 1.45), brace_r = S.pick(0.55, 0.65, 0.8), rail_r = S.pick(0.55, 0.6, 0.75);
    // ---- four legs, and cross-braces between them in the planes that face the south (the braces in the planes that
    // face east and west would lie along the legs on the screen); a foot plate under each
    for (const double sy : {-1.0, 1.0})
        for (const double sx : {-1.0, 1.0}) {
            const double x = q.cx + sx * q.leg, y = q.cy + sy * q.leg;
            so.cylinder(V3{x, y, 0}, leg_r, q.legs + S.d(1.0), iron);
            const double fp = S.d(2.2);
            so.box(V3{x - fp, y - fp, 0}, V3{x + fp, y + fp, S.d(1.2)}, [=](const Surf& f) -> Paint {
                if (grimy(S, f.p.z, f.p.x, id, look)) return Paint{kGrime, 4};
                return metal_at(Metal::iron, f, id, look, -1);
            });
        }
    const double z0 = S.d(4.0), z1 = q.legs - S.d(3.0);
    for (const double sy : {-1.0, 1.0}) {
        if (sy < 0 && S.small()) continue;  // the back braces would only crowd a small tank
        const double y = q.cy + sy * q.leg;
        so.rod(V3{q.cx - q.leg, y, z0}, V3{q.cx + q.leg, y, z1}, brace_r, iron);
        so.rod(V3{q.cx + q.leg, y, z0}, V3{q.cx - q.leg, y, z1}, brace_r, iron);
        so.rod(V3{q.cx - q.leg, y, z1}, V3{q.cx + q.leg, y, z1}, brace_r, iron);  // a tie under the tank
    }
    // ---- the tank: courses of plates, each a level ring round it (the front half of an ellipse on the screen), their
    // laps lit and riveted; seams up between two plates, every other course half a plate along
    const double course = S.d(16.0), plate = S.d(22.0), pitch = S.pick(3.0, 3.0, 4.0);
    const double floor_z = q.legs;
    so.cylinder(V3{q.cx, q.cy, floor_z}, q.R, q.wall - floor_z, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) {
            if (look.snowy) return Paint{kSnow, 7};
            // the flat roof: plates, and a square hatch where the ladder comes up
            // (its edge a pixel of the screen all round: a row of it at its front and back)
            const double hx = f.u, hy = f.v - (q.R - S.d(6.0));
            const double hs = S.d(3.5);
            if (std::fabs(hx) <= hs && std::fabs(hy) <= hs) return std::fabs(hx) > hs - 1 || std::fabs(hy) > hs - V.run_of_rows(1) ? metal_at(Metal::iron, f, id, look, -2) : metal_at(Metal::iron, f, id, look, -1);
            if (!S.small() && floor_mod(cell(f.u + 256), cell(plate)) == 0) return paint_at(coat, Metal::iron, f, id, look, -1);
            return paint_at(coat, Metal::iron, f, id, look, -1);
        }
        const double up = f.v;
        const int c = cell(up / course);
        const double in_course = up - c * course;
        // the foot of the tank, grimy with the years
        if (in_course < 1.0) return paint_at(coat, Metal::iron, f, id, look, 1);  // the lap of the course below, lit
        if (in_course < 2.0 && rivet_at(S, f.u, pitch)) return metal_at(Metal::iron, f, id, look, 2);
        const double off = (c % 2) * plate * 0.5;
        const double a = f.u + 4096 * plate + off;
        const double seam = a - std::floor(a / plate) * plate;
        if (seam < 1.0 && !S.small()) return paint_at(coat, Metal::iron, f, id, look, -1);
        if (seam >= 1.0 && seam < 2.0 && rivet_at(S, up, pitch)) return metal_at(Metal::iron, f, id, look, 1);
        return paint_at(coat, Metal::iron, f, id, look);
    });
    // ---- the roof: flat (the top of the tank), a shallow cone or a dome
    if (b.roof == 1)
        so.cone(V3{q.cx, q.cy, q.wall}, q.R + S.d(0.5), q.roof, [=](const Surf& f) -> Paint {
            if (look.snowy) return Paint{kSnow, f.band >= 7 ? 8 : 7};
            return paint_at(coat, Metal::iron, f, id, look, -1);
        });
    else if (b.roof == 2)
        so.dome(V3{q.cx, q.cy, q.wall}, q.R + S.d(0.5), q.roof, [=](const Surf& f) -> Paint {
            if (look.snowy) return Paint{kSnow, f.band >= 7 ? 8 : 7};
            return paint_at(coat, Metal::iron, f, id, look, -1);
        });
    // ---- the railing round its top: posts at the rim, a ring rail on them (a level circle, so an ellipse on the screen,
    // as wide all round), and a middle rail where the tiles are large enough to show it
    const double rr = q.R - S.d(1.0), top = q.wall + q.rail;
    const int posts = q.R > S.d(20.0) ? 12 : 8;
    for (int k = 0; k < posts; ++k) {
        double s = 0, c = 1;
        detmath::sincos_sym(static_cast<double>(k) / posts + 0.5 / posts, s, c);
        so.cylinder(V3{q.cx + rr * s, q.cy + rr * c, q.wall}, rail_r, q.rail, iron);
    }
    const double rw = S.pick(1.0, 1.3, 1.6);
    level_ring(so, V3{q.cx, q.cy, top}, rr, rw, [=](const Surf& f) -> Paint {
        if (look.snowy) return Paint{kSnow, 7};
        return metal_at(Metal::iron, f, id, look, -1);
    });
    if (!S.small()) level_ring(so, V3{q.cx, q.cy, q.wall + q.rail * 0.5}, rr, rw - 0.6, [=](const Surf& f) { return metal_at(Metal::iron, f, id, look, -2); });
    // ---- the ladder up its south face, from the ground through the railing
    const double step = S.pick(4.0, 6.0, 8.0);
    for (const double x : {q.lx0, q.lx1}) so.rod(V3{x, q.ly, 0}, V3{x, q.ly, top + S.d(1.0)}, rail_r, iron);
    for (double z = step * 0.75; z < q.wall; z += step) so.rod(V3{q.lx0, q.ly, z}, V3{q.lx1, q.ly, z}, rail_r * 0.85, iron);
    const int ext = inlets(S, so, b, look);
    finish(so, 0, ext);
}

int tank_height(const Scale& S, const Building& b) {
    const TankPlan q = tank_plan(S, b);
    return static_cast<int>(std::ceil(std::max(q.total + S.d(1.0), q.wall + q.roof))) + S.px(2);
}

std::vector<Round> tank_rounds(const Scale& S, const Building& b, int) {
    const TankPlan q = tank_plan(S, b);
    const Projection V = object_view(S, b);
    Round top;
    top.what = Round::top;
    top.x = q.cx, top.y = V.row(V3{q.cx, q.cy, q.wall}), top.r = q.R, top.ry = V.rows_back(q.R), top.plain = true;  // the hatch is square, and by the ladder
    return {top};
}

// =============================================================== engine ==

// Where the parts of an engine stand in a frame, in pixels of its rectangle on tiles of S.T pixels.
struct EnginePlan {
    bool east = true;
    double bx0 = 0, bx1 = 0, by0 = 0, by1 = 0, bz = 0;    // the bed
    double wx = 0, wy = 0, wz = 0, R = 0, t = 0;          // the flywheel: its middle, the plane of its south face
    double rim = 0, spoke = 0;
    double turn = 0;                                      // how far it has turned, clockwise on the screen
    double rc = 0, rod = 0;                               // the crank, the connecting rod
    double py = 0;                                        // the plane of the rods, in front of the wheel
    double pin_x = 0, pin_z = 0;                          // the crank pin
    double head = 0;                                      // the crosshead, along x
    double cx0 = 0, cx1 = 0, cr = 0;                      // the cylinder: its ends (cx1 toward the wheel), its radius
    double g1 = 0;                                        // where the guides end, toward the wheel
};

constexpr int kEngineSpokes = 3;

EnginePlan engine_plan(const Scale& S, const Building& b, int frame) {
    EnginePlan q;
    q.east = b.shape != 1;
    const bool big = b.w >= 3;
    const double X = S.T * b.w, Y = S.T * b.h;
    // (its bed 1.25 m deep: on a tile of two metres back it takes most of the ground, the wheel and the cylinder over it)
    q.by1 = Y - S.d(2.0);
    q.by0 = q.by1 - S.d(40.0);
    q.bz = S.d(9.0);
    q.bx0 = S.d(2.0);
    q.bx1 = X - S.d(2.0);
    q.R = S.d(big ? 22.0 : 15.0);
    q.t = S.d(4.0);
    q.rim = S.pick(1.5, 2.5, 3.0);
    q.spoke = S.pick(1.4, 2.0, 2.6);
    q.wx = q.east ? q.bx1 - q.R - S.d(1.0) : q.bx0 + q.R + S.d(1.0);
    q.wy = q.by0 + (q.by1 - q.by0) * 0.45;
    q.wz = q.bz + q.R * 0.74;
    q.py = q.wy + S.d(2.5);
    q.rc = q.R * 0.45;
    q.rod = q.rc * 2.3;
    // one turn in the loop: the spokes and the crank come round to where they were (the crank pin rides on spoke 0)
    q.turn = static_cast<double>(((frame % kSmokeFrames) + kSmokeFrames) % kSmokeFrames) / kSmokeFrames;
    double s = 0, c = 1;
    detmath::sincos_sym(q.turn, s, c);
    q.pin_x = q.wx + q.rc * s;
    q.pin_z = q.wz + q.rc * c;
    const double dir = q.east ? 1.0 : -1.0;  // from the cylinder toward the wheel
    const double dz = q.pin_z - q.wz;
    q.head = q.pin_x - dir * std::sqrt(std::max(0.0, q.rod * q.rod - dz * dz));
    q.cr = S.d(big ? 6.0 : 5.0);
    q.cx1 = q.wx - dir * (q.rod + q.rc + S.d(3.0));
    const double far = q.east ? q.bx0 + S.d(2.0) : q.bx1 - S.d(2.0);
    q.cx0 = far;
    q.g1 = q.wx - dir * (q.rod - q.rc - S.d(3.0));
    return q;
}

void settle_engine(Building& b, FeatureRng& rng) {
    const int bed = rng.chance(0.5) ? 1 : 0;
    if (b.wall < 0) b.wall = bed;
    const int side = rng.chance(0.5) ? 1 : 0;
    if (b.shape < 0) b.shape = side;
    const int paint = rng.below(4);
    if (b.paint < 0) b.paint = paint;
}

void draw_engine(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const Projection& V = so.view();
    const EnginePlan q = engine_plan(S, b, look.frame);
    const uint64_t id = b.seed;
    const uint8_t coat = coat_of(b.paint);
    const bool stone = b.wall == 0;
    const auto iron = [=](const Surf& f) { return metal_at(Metal::iron, f, id, look); };
    Look polished;  // polished: it does not rust
    polished.seed = id;
    const auto steel = [=](const Surf& f) { return metal_at(Metal::steel, f, id ^ 0x77, polished, 1); };
    // ---- the bed: blocks of dressed stone, or cast iron with a lit edge and bolts along it
    const int block = S.pick(8, 12, 16), crs = S.pick(4, 4, 5);
    so.box(V3{q.bx0, q.by0, 0}, V3{q.bx1, q.by1, q.bz}, [=](const Surf& f) -> Paint {
        const bool top = f.face == Face::top;
        if (top && look.snowy) return Paint{kSnow, 7};
        if (stone) {
            const int u = cell(f.u), v = cell(f.v);
            const int c = top ? 0 : v / crs;
            if (!top && floor_mod(v, crs) == crs - 1) return Paint{kJoint, 4};
            if (floor_mod(u + (c % 2) * block / 2, block) == block - 1) return Paint{kJoint, top ? 5 : 4};
            if (!top && grimy(S, f.v, f.u, id, look)) return Paint{kGrime, 4};
            return Paint{kStone, f.band - (top ? 1 : 0) - (hash3(id, floor_div(u + (c % 2) * block / 2, block), c) % 3 == 0 ? 1 : 0)};
        }
        if (!top && f.v > q.bz - S.d(2.0)) return metal_at(Metal::iron, f, id, look, 1);  // the moulded edge
        if (top && f.v < V.run_of_rows(S.d(2.0)) && rivet_at(S, f.u, S.d(6.0))) return metal_at(Metal::iron, f, id, look, 2);  // (along its back edge, two rows of the screen deep)
        if (!top && grimy(S, f.v, f.u, id, look)) return Paint{kGrime, 4};
        return metal_at(Metal::iron, f, id, look, -1);
    });
    // ---- the flywheel: three spokes, painted, its rim of bare iron; turned by the frame, the crank pin on spoke 0
    spoked_wheel(so, V3{q.wx, q.wy, q.wz}, q.R, q.t, kEngineSpokes, q.turn, q.rim, q.spoke, [=](const Surf& f) -> Paint {
        const double d2 = (f.p.x - q.wx) * (f.p.x - q.wx) + (f.p.z - q.wz) * (f.p.z - q.wz);
        if (f.face != Face::south || d2 >= (q.R - q.rim) * (q.R - q.rim)) return metal_at(Metal::steel, f, id, look, -1);
        return paint_at(coat, Metal::iron, f, id, look);
    });
    // ---- the crank pin, standing out of the spoke toward the viewer
    so.lying(V3{q.pin_x, q.wy - S.d(0.5), q.pin_z}, V3{q.pin_x, q.py + S.d(1.5), q.pin_z}, S.pick(1.0, 1.3, 1.7), steel);
    // ---- the cylinder: painted, banded with brass, its covers of iron; a block under it, a steam chest on it
    const double c0 = std::min(q.cx0, q.cx1), c1 = std::max(q.cx0, q.cx1), len = c1 - c0;
    so.box(V3{c0 + len * 0.2, q.py - q.cr * 0.5, q.bz - S.d(1.0)}, V3{c1 - len * 0.2, q.py + q.cr * 0.5, q.wz - q.cr * 0.7}, [=](const Surf& f) -> Paint {
        if (f.face == Face::top && look.snowy) return Paint{kSnow, 7};
        return metal_at(Metal::iron, f, id, look, -1);
    });
    so.lying(V3{c0, q.py, q.wz}, V3{c1, q.py, q.wz}, q.cr, [=](const Surf& s) -> Paint {
        if (look.snowy && s.n.z > 0.72) return Paint{kSnow, 7};
        const Surf f = on_drum(s);
        const double u = f.p.x - c0;
        const double cover = S.d(2.0);
        if (u < cover || u > len - cover) return metal_at(Metal::iron, f, id, look, u < cover ? 0 : 1);
        if (std::fabs(u - len / 3) < 0.5 || std::fabs(u - 2 * len / 3) < 0.5 || (S.small() && std::fabs(u - len / 2) < 0.5)) return metal_at(Metal::brass, f, id, look, 1);
        return paint_at(coat, Metal::iron, f, id, look);
    });
    so.box(V3{c0 + len * 0.3, q.py - q.cr * 0.5, q.wz + q.cr * 0.5}, V3{c1 - len * 0.3, q.py + q.cr * 0.5, q.wz + q.cr + S.d(2.0)}, [=](const Surf& f) -> Paint {
        if (f.face == Face::top && look.snowy) return Paint{kSnow, 7};
        if (f.face == Face::top) return metal_at(Metal::brass, f, id, look);
        return metal_at(Metal::iron, f, id, look);
    });
    // ---- the guides, above and below the line of the rods, from the cylinder to past the crosshead's stroke
    const double gap = S.d(2.6), bar = S.pick(1.0, 1.2, 1.6), g0 = std::min(q.cx1, q.g1), g1 = std::max(q.cx1, q.g1);
    for (const double sz : {-1.0, 1.0}) {
        const double z = q.wz + sz * gap;
        so.box(V3{g0, q.py - S.d(1.2), sz < 0 ? z - bar : z}, V3{g1, q.py + S.d(1.2), sz < 0 ? z : z + bar}, steel);
    }
    // ---- the piston rod, the crosshead, the connecting rod to the crank pin
    so.rod(V3{q.cx1, q.py, q.wz}, V3{q.head, q.py, q.wz}, S.pick(0.6, 0.8, 1.0), steel);
    const double hl = S.d(2.8);
    so.box(V3{q.head - hl, q.py - S.d(1.6), q.wz - gap + 0.3}, V3{q.head + hl, q.py + S.d(1.6), q.wz + gap - 0.3}, iron);
    so.rod(V3{q.head, q.py + S.d(0.5), q.wz}, V3{q.pin_x, q.py + S.d(0.5), q.pin_z}, S.pick(0.9, 1.2, 1.6), steel);
    const int ext = inlets(S, so, b, look);
    finish(so, 0, ext);
}

int engine_height(const Scale& S, const Building& b) {
    const EnginePlan q = engine_plan(S, b, 0);
    return static_cast<int>(std::ceil(q.wz + q.R)) + S.px(2);
}

std::vector<Round> engine_rounds(const Scale& S, const Building& b, int frame) {
    const EnginePlan q = engine_plan(S, b, frame);
    const Projection V = object_view(S, b);
    Round w;  // the flywheel, standing in a plane that faces the south: a circle
    w.what = Round::wheel;
    w.x = q.wx, w.y = V.row(V3{q.wx, q.wy, q.wz}), w.r = w.ry = q.R, w.spokes = kEngineSpokes, w.turn = q.turn, w.rim = q.rim, w.plain = false;
    Round pin;  // the end of the crank pin, facing the south
    pin.what = Round::end;
    pin.x = q.pin_x, pin.y = V.row(V3{q.pin_x, q.py + S.d(1.5), q.pin_z}), pin.r = pin.ry = S.pick(1.0, 1.3, 1.7), pin.plain = true;
    return {w, pin};
}

}  // namespace

// ================================================================ kinds ==

const ObjectDef& boiler_def() {
    static const ObjectDef def = {
        {"boiler", 3, 1, 2, 1, 4, 1, 112, "a boiler: a drum on a firebox of brick, a stack, meters, a valve, a safety valve that lets off steam"},
        {{{"make", {"riveted", "lagged"}}, &Building::wall},
         {{"stack", {"iron", "brick"}}, &Building::roof},
         {{"fire", {"west", "east"}}, &Building::shape},
         {{"size", {"small", "large"}}, &Building::storeys}},
        settle_boiler,
        draw_boiler,
        boiler_height,
        always,
        boiler_rounds,
        nullptr,
    };
    return def;
}

const ObjectDef& tank_def() {
    static const ObjectDef def = {
        {"tank", 2, 1, 1, 1, 3, 2, 144, "a tank on four braced legs, banded and riveted, a ladder up its front, a railing round its top"},
        {{{"high", {"2", "3", "4"}}, &Building::storeys}, {{"roof", {"flat", "cone", "dome"}}, &Building::roof}, {{"paint", {"green", "blue", "red", "ochre"}}, &Building::paint}},
        settle_tank,
        draw_tank,
        tank_height,
        [](const Building&, const Look&) { return false; },
        tank_rounds,
        nullptr,
    };
    return def;
}

const ObjectDef& engine_def() {
    static const ObjectDef def = {
        {"engine", 3, 1, 2, 1, 3, 1, 96, "a steam engine on a bed: a cylinder, its rods, and a flywheel of three spokes that turns"},
        {{{"bed", {"stone", "iron"}}, &Building::wall}, {{"wheel", {"east", "west"}}, &Building::shape}, {{"paint", {"green", "blue", "red", "ochre"}}, &Building::paint}},
        settle_engine,
        draw_engine,
        engine_height,
        always,
        engine_rounds,
        nullptr,
    };
    return def;
}

}  // namespace spritegen::tiles::building_detail
