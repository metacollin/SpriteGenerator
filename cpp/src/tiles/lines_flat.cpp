// Tile generator: lines that lie low (see lines.hpp): a pipe of iron or of
// copper on low brackets, a conduit of the machine age with light running
// along it, and a track of two rails on sleepers.
//
// A pipe and a conduit stand a hand or so off the ground: a run from west to
// east shows its top, half as deep as it is, and its front; one from north to
// south its top, as wide as it is. Where runs meet, a fitting sits on the
// node: an elbow, a tee, a cross, a cap at an end; a box shows its top half as
// deep as it is wide. A track lies on the ground; it turns at its node in a
// quarter circle, and near the edges of its tiles it runs straight, so that a
// curve meets the next tile as a straight track does. Across a track from
// west to east its gauge, its sleepers and its bed show half as deep as they
// are long; its rails and the widths of its sleepers stay as many pixels as
// they were, so that they read.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "lines_internal.hpp"
#include "spritegen/detmath.hpp"

namespace spritegen::tiles::line_detail {

namespace {

// ================================================================= pipe ==
//
// A round pipe on brackets that stand on the ground halfway along each run.
// Iron rusts in spots with the years; copper darkens to brown and then turns
// green. Fittings sit at nodes: a cast box where runs meet, a cap at an
// end, and on some straight tiles a flange with bolts, a valve with a hand
// wheel (a ring with spokes) or a valve with a lever.

enum PipeInk : uint8_t { kPBody = 1, kPFit, kPSpot, kPSpot2, kPDark, kPRed, kPSnow };

Inks pipe_inks(const Tint& t, int design) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    k.add(Ramp{});
    if (design == 1) {
        k.add(ramp_of(t, Stuff::rust, 0.620, 0.105, 46 + j, 0.95));  // copper
        k.add(ramp_of(t, Stuff::rust, 0.700, 0.095, 86 + j, 0.9));   // brass fittings
        k.add(ramp_of(t, Stuff::rust, 0.480, 0.065, 40 + j, 0.9));   // copper turned brown
        k.add(ramp_of(t, Stuff::rust, 0.660, 0.062, 175 + j, 0.85)); // verdigris
    } else {
        const bool cold = world_of(t) != 0;
        k.add(ramp_of(t, Stuff::metal, 0.480, 0.016, (cold ? 225 : 245) + j, 0.95));  // iron
        k.add(ramp_of(t, Stuff::metal, 0.400, 0.018, (cold ? 225 : 245) + j, 0.95));  // its fittings, darker
        k.add(ramp_of(t, Stuff::rust, 0.480, 0.090, 44 + j, 0.9));                     // rust
        k.add(ramp_of(t, Stuff::rust, 0.400, 0.075, 38 + j, 0.9));                     // deep rust
    }
    k.add(ramp_of(t, Stuff::metal, 0.300, 0.012, 250, 0.8));  // brackets
    k.add(ramp_of(t, Stuff::dye, 0.520, 0.150, 27, 0.9));     // the hand wheels and levers: red
    k.add(snow_ramp(t));
    return k;
}

struct Pipe {
    int r;        // radius
    int zc;       // the height of its axis
    int box;      // half the side of a fitting
};

Pipe pipe_of(const LineCtx& c) { return Pipe{c.S.pick(2, 3, 4), c.S.pick(4, 5, 7), c.S.pick(3, 4, 5)}; }

void pipe_geometry(LineCtx& c) {
    c.nx = c.T / 2;
    c.ny = c.S.pick(10, 15, 20);
}

// The ramp of a pixel of the pipe's body as it ages: `along` the pipe, and
// `up` how near the pixel is to its top (0 at the bottom, 2 on the top).
// Copper darkens to brown, then turns green where the rain lies, on its top,
// with streaks running down; iron rusts from below, in patches along it.
// Patches, not speckle: they come in runs along the pipe.
uint8_t pipe_ramp(const LineCtx& c, uint8_t ramp, int along, int up) {
    if (c.weather == 0) return ramp;
    const int T = c.T, a = ((along % T) + T) % T;
    const uint64_t run = spot(c, 71, a / c.S.pick(2, 3, 4), 0);
    if (c.design == 1) {
        if (c.weather == 1) return up == 2 && (run & 7) == 0 ? uint8_t{kPSpot2} : uint8_t{kPSpot};
        return up >= 1 || (run & 3) == 0 ? uint8_t{kPSpot2} : uint8_t{kPSpot};
    }
    if (c.weather == 1) return up == 0 && (run & 3) == 0 ? uint8_t{kPSpot} : ramp;
    if (up == 0) return (run & 3) == 0 ? uint8_t{kPSpot2} : uint8_t{kPSpot};
    return up == 1 && (run & 3) != 1 ? uint8_t{kPSpot} : ramp;
}

// The tone across a pipe: k from 0 (the lit side: top, or west) to n - 1.
int pipe_tone(int k, int n) {
    // a highlight a little in from the lit edge, then the body, darker toward the far side
    if (k == 0) return 5;
    if (k == 1) return 7;
    if (k == 2 && n > 6) return 6;
    if (k == n - 1) return 2;
    if (k == n - 2) return 3;
    return k < n / 2 + 1 ? 5 : 4;
}

// A pipe from west to east lies with its axis over the middle of its ground
// row gy, zc pixels up: a cylinder lying along x, as the solids draw one and
// as an object draws the pipe that runs into it (see inlets() in
// objects.cpp), so that the two meet to the pixel. A disc of radius `rad`
// that stands across that axis (the section of the pipe, a flange, a blind
// flange) shows on the screen on the rows whose rays meet it: from first to
// last.
struct Band {
    int first = 0, last = -1;
    int n() const { return last - first + 1; }
};
V3 axis_ew(const LineCtx& c, int gy, double zc) { return V3{0, c.V.ground(0, gy + 0.5).y, zc}; }
Band disc_rows(const LineCtx& c, int gy, double zc, double rad) {
    const V3 axis = axis_ew(c, gy, zc), d = c.V.ray();
    const double mid = c.V.row(axis);
    Band b;
    b.first = 1 << 20;
    for (int R = static_cast<int>(std::floor(mid - 3 * rad)) - 2; R <= static_cast<int>(std::ceil(mid + 3 * rad)) + 2; ++R) {
        // the ray of the pixel's middle: where it comes nearest the axis, across the ground and up
        const V3 o = c.V.ground(0, R + 0.5);
        const double ey = o.y - axis.y, ez = o.z - axis.z, t = -(ey * d.y + ez * d.z) / (d.y * d.y + d.z * d.z);
        const double ny = ey + t * d.y, nz = ez + t * d.z;
        if (ny * ny + nz * nz > rad * rad) continue;
        b.first = std::min(b.first, R);
        b.last = std::max(b.last, R);
    }
    if (b.last < 0) b.first = 0;
    return b;
}

// The shadow on the ground of a cylinder lying along x from column x0 to x1
// (inclusive), round the axis of a pipe from west to east of radius `rad`:
// the ground pixels whose rays toward the view's light meet it, as the solids
// cast it.
void shade_ew(Pen& p, int x0, int x1, int gy, double zc, double rad) {
    const LineCtx& c = p.c;
    const V3 axis = axis_ew(c, gy, zc), L = c.V.to_light();
    const int reach = static_cast<int>(std::ceil(zc + rad)) + 2;
    for (int G = gy - reach; G <= gy + reach; ++G)
        for (int x = x0 - 2; x <= x1 + reach; ++x) {
            const V3 g = c.V.ground(x + 0.5, G + 0.5);
            // along g + t L: (y, z) within rad of the axis, for some t > 0
            const double ey = g.y - axis.y, ez = g.z - axis.z;
            const double A = L.y * L.y + L.z * L.z, B = 2 * (ey * L.y + ez * L.z), C = ey * ey + ez * ez - rad * rad;
            const double disc = B * B - 4 * A * C;
            if (disc < 0) continue;
            const double t1 = (-B + std::sqrt(disc)) / (2 * A), t0 = (-B - std::sqrt(disc)) / (2 * A);
            if (t1 <= 1e-6) continue;
            const double at = g.x + 0.5 * (std::max(t0, 1e-6) + t1) * L.x;  // where along the pipe it meets it
            if (at < x0 || at >= x1 + 1) continue;
            p.darken(x, G);
        }
}

// A pipe from west to east at ground row gy, columns x0 to x1: its top and
// its front, banded from its top down as it turns from the light; and, if
// `shadow`, its shadow: that of the whole pipe, which stands clear of the
// ground.
void pipe_ew(Pen& p, int x0, int x1, int gy, const Pipe& q, uint8_t ramp, bool shadow = true) {
    const LineCtx& c = p.c;
    const Band b = disc_rows(c, gy, q.zc, q.r);
    const int n = b.n();
    for (int x = x0; x <= x1; ++x)
        for (int k = 0; k < n; ++k) {
            const uint8_t r = pipe_ramp(c, ramp, x, k < n / 3 ? 2 : (k < 2 * n / 3 ? 1 : 0));
            p.screen(x, b.first + k, r, pipe_tone(k, n));
            if (k == 0 && c.snowy) p.screen(x, b.first - 1, kPSnow, 7);
        }
    if (shadow) shade_ew(p, x0, x1, gy, q.zc, q.r);
}

// A pipe from north to south at column... its middle at nx, ground rows y0 to y1: its top.
void pipe_ns(Pen& p, int y0, int y1, const Pipe& q, uint8_t ramp, bool shadow = true) {
    const LineCtx& c = p.c;
    const int n = 2 * q.r, x0 = c.nx - q.r;
    for (int gy = y0; gy <= y1; ++gy)
        for (int k = 0; k < n; ++k) {
            const int dx = 2 * k + 1 - n;  // across, in half pixels
            const int z = q.zc + static_cast<int>(std::lround(std::sqrt(static_cast<double>(n * n - dx * dx)) / 2.0)) - 1;
            // seen from above, its top is the middle of it
            const int off = std::abs(2 * k + 1 - n);
            const uint8_t r = pipe_ramp(c, ramp, gy, off < n / 2 ? 2 : (off < n - 1 ? 1 : 0));
            p.put(x0 + k, gy, z, r, pipe_tone(k, n), false);
            if (shadow) p.cast(x0 + k, gy, q.zc);
            if (c.snowy && off <= 1) p.put(x0 + k, gy, z + 1, kPSnow, k < n / 2 ? 8 : 7, false);
        }
}

// A bracket under the pipe: a low saddle of dark iron.
void bracket(Pen& p, int gx, int gy, bool vertical, const Pipe& q) {
    const LineCtx& c = p.c;
    const int h = q.zc - q.r;  // up to the pipe's underside
    if (!vertical) {
        // seen from the front, under the pipe and up into it (the pipe is drawn over it)
        const int w = c.S.pick(2, 2, 3);
        for (int z = 0; z < q.zc; ++z)
            for (int i = 0; i < w; ++i) p.put(gx - w / 2 + i, gy + c.rows(1), z, kPDark, z == 0 ? 3 : (i == 0 ? 5 : 3), z <= h);
    } else {
        // its feet stick out on both sides of the pipe
        const int out = c.S.pick(1, 2, 2), d = c.S.pick(1, 2, 2);
        for (int gy2 = gy; gy2 < gy + d; ++gy2)
            for (int i = 1; i <= out; ++i) {
                for (int z = 0; z <= h; ++z) {
                    p.put(c.nx - q.r - i, gy2, z, kPDark, z == h ? 6 : 4);
                    p.put(c.nx + q.r - 1 + i, gy2, z, kPDark, z == h ? 5 : 3);
                }
            }
    }
}

void pipe_run(Pen& p, bool vertical) {
    const LineCtx& c = p.c;
    const Pipe q = pipe_of(c);
    const int T = c.T, nx = c.nx, ny = c.ny;
    if (!vertical) {
        // brackets a quarter of a tile on either side of the edge, then the pipe from one fitting to the next
        bracket(p, nx + T / 4, ny, false, q);
        bracket(p, nx + 3 * T / 4, ny, false, q);
        pipe_ew(p, nx + 1, nx + T - 1, ny, q, kPBody);
        return;
    }
    // from north to south, back to front: the pipe, its brackets
    pipe_ns(p, ny + 1, ny + T - 1, q, kPBody);
    bracket(p, nx, ny + T / 4, true, q);
    bracket(p, nx, ny + 3 * T / 4, true, q);
}

// The rows of the ground of a box at the node, 2 half pixels deep: its back row, its front row.
struct Rows {
    int back, front;
};
Rows node_rows(const LineCtx& c, int half) {
    const int n = c.rows(2 * half);
    return Rows{c.ny - n / 2, c.ny - n / 2 + n - 1};
}

// A fitting at the node: a box of cast metal, 2 half pixels on a side, its top and its front.
void fit_box(Pen& p, int half, uint8_t ramp) {
    const LineCtx& c = p.c;
    const int nx = c.nx;
    const Pipe q = pipe_of(c);
    const Rows r = node_rows(c, half);
    const int z0 = q.zc - half, z1 = q.zc + half;
    for (int gy = r.back; gy <= r.front; ++gy)
        for (int x = nx - half; x < nx + half; ++x) {
            const bool rim = x == nx - half || gy == r.back;
            const bool far = x == nx + half - 1;
            p.put(x, gy, z1, c.snowy ? uint8_t{kPSnow} : ramp, rim ? 7 : (far ? 4 : 6));
        }
    for (int z = z1 - 1; z >= std::max(0, z0); --z)
        for (int x = nx - half; x < nx + half; ++x) {
            const bool left = x == nx - half, right = x == nx + half - 1;
            p.put(x, r.front, z, ramp, left ? 5 : (right ? 2 : (z == z1 - 1 ? 5 : 4)));
        }
}

void pipe_node(Pen& p, uint8_t mask, int variant, int /*pattern*/) {
    const LineCtx& c = p.c;
    const Pipe q = pipe_of(c);
    const int nx = c.nx, ny = c.ny;
    const bool straight = straight_mask(mask);
    if (!straight || variant == 0) {
        if (straight) {
            // a plain joint: the pipe runs on through the node
            if (mask & kLineE) pipe_ew(p, nx - q.r, nx + q.r, ny, q, kPBody);
            else pipe_ns(p, ny - q.r, ny + q.r, q, kPBody);
            return;
        }
        const bool end = mask == kLineN || mask == kLineE || mask == kLineS || mask == kLineW;
        if (end) {
            // a cap: the pipe runs on to the node, and a blind flange closes it
            const int a = q.r + c.S.pick(0, 1, 1);
            if (mask == kLineE || mask == kLineW) {
                const int dir = mask == kLineE ? 1 : -1;
                pipe_ew(p, dir > 0 ? nx - 1 : nx - a, dir > 0 ? nx + a : nx, ny, q, kPBody);
                const int fx = dir > 0 ? nx - 2 : nx;
                const Band b = disc_rows(c, ny, q.zc, q.r + 1);
                const int n = b.n();
                for (int i = 0; i < 2; ++i)
                    for (int k = 0; k < n; ++k) p.screen(fx + i, b.first + k, kPFit, k == 0 ? 7 : (k == n - 1 ? 2 : (i == 0 ? 6 : 4)));
                shade_ew(p, fx, fx + 1, ny, q.zc, q.r + 1);
            } else if (mask == kLineS) {
                pipe_ns(p, ny - 1, ny + a, q, kPBody);
                for (int k = -1; k <= 2 * q.r; ++k) {
                    p.put(nx - q.r + k, ny - 1, q.zc + q.r, kPFit, k < q.r ? 7 : 5);
                    p.put(nx - q.r + k, ny, q.zc + q.r, kPFit, k < q.r ? 6 : 4);
                }
            } else {
                // the pipe comes from the north and ends facing the front: its blind flange is a plain disc
                pipe_ns(p, ny - a, ny, q, kPBody);
                const int rr = q.r + 1;
                for (int dz = -rr; dz <= rr; ++dz)
                    for (int dx = -rr; dx < rr; ++dx) {
                        const int d2 = (2 * dx + 1) * (2 * dx + 1) + 4 * dz * dz;
                        if (d2 > 4 * rr * rr) continue;
                        const bool rim = d2 > 4 * (rr - 1) * (rr - 1);
                        const int lit = -(2 * dx + 1) + 2 * dz;  // toward the upper left
                        p.put(nx + dx, ny + 1, q.zc + dz, kPFit, rim ? (lit > 0 ? 7 : 3) : (lit > 0 ? 6 : 5));
                    }
            }
            return;
        }
        // an elbow, a tee or a cross: a cast box; a pipe that leaves it to the south passes before its front (as far
        // as its front shows on the screen)
        fit_box(p, q.box, kPFit);
        const int front = node_rows(c, q.box).front;
        if (mask & kLineS) pipe_ns(p, front + 1, front + q.zc + q.r - std::max(0, q.zc - q.box), q, kPBody, false);
        return;
    }
    // straight tiles with a fitting
    const bool ew = mask == (kLineE | kLineW);
    if (ew) pipe_ew(p, nx - q.r - 2, nx + q.r + 1, ny, q, kPBody);
    else pipe_ns(p, ny - q.r - 2, ny + q.r + 1, q, kPBody);
    if (variant == 1) {
        // a flange: a ring a size larger than the pipe, with bolts round it
        const int w = c.S.pick(2, 3, 3);
        if (ew) {
            const Band b = disc_rows(c, ny, q.zc, q.r + 2);
            const int n = b.n();
            for (int i = 0; i < w; ++i)
                for (int k = 0; k < n; ++k) {
                    const bool bolt = (k == 1 || k == n - 2) && i == w / 2;
                    p.screen(nx - w / 2 + i, b.first + k, kPFit, bolt ? 8 : (k == 0 ? 7 : (k == n - 1 ? 2 : (i == 0 ? 6 : (i == w - 1 ? 3 : 5)))));
                }
            shade_ew(p, nx - w / 2, nx - w / 2 + w - 1, ny, q.zc, q.r + 2);
        } else {
            for (int gy = ny - w / 2; gy < ny - w / 2 + w; ++gy)
                for (int k = -2; k < 2 * q.r + 2; ++k) {
                    const bool bolt = (k == -1 || k == 2 * q.r) && gy == ny - w / 2 + w / 2;
                    p.put(nx - q.r + k, gy, q.zc + q.r + 1, kPFit, bolt ? 8 : (k == -2 ? 6 : (k == 2 * q.r + 1 ? 3 : (gy == ny - w / 2 ? 7 : 5))));
                }
        }
        return;
    }
    // a valve: a body a size larger than the pipe, and on it a hand wheel or a lever
    const int half = q.box - 1;
    fit_box(p, half, kPFit);
    const int stem = q.zc + half + c.S.pick(1, 1, 1);
    p.put(nx - 1, ny, stem, kPDark, 5);
    // (under a hand wheel the stem is the hub's column alone: nothing dark shows between its spokes)
    if (c.T > 16 && variant != 2) p.put(nx, ny, stem, kPDark, 3);
    if (variant == 2) {
        // a hand wheel lying flat over the valve: a ring and its spokes, level (dy pixels from north to south on a row
        // e of the screen)
        const int rw = c.S.pick(2, 3, 4), zw = stem + 1;
        const int ew = static_cast<int>(std::lround(c.V.rows_back(rw)));
        for (int e = -ew; e <= ew; ++e)
            for (int dx = -rw; dx <= rw; ++dx) {
                const double dy = c.V.run_of_rows(e);
                const double d2 = dx * dx + dy * dy;
                const bool ring = d2 <= rw * rw + rw / 2 && d2 >= (rw - 1) * (rw - 1) + (rw > 2 ? 1 : 0);
                const bool spoke = (dx == 0 || dy == 0) && d2 < (rw - 1) * (rw - 1) + 1 && d2 > 0;
                if (!ring && !spoke) continue;
                const double lit = -(dx + dy);
                p.put(nx - 1 + dx, ny + e, zw, kPRed, ring ? (lit > 0 ? 7 : (lit < -rw ? 3 : 5)) : 4);
            }
        p.put(nx - 1, ny, zw, kPRed, 6);  // the hub, where the spokes meet
    } else {
        // a lever: a bar from the stem, out to the east and up, with a red grip
        const int len = c.S.pick(4, 5, 7);
        for (int i = 0; i < len; ++i) {
            const bool grip = i >= len - c.S.pick(1, 2, 2);
            p.put(nx + i, ny, stem + 1 + i / 2, grip ? kPRed : kPDark, grip ? 6 : (i % 2 ? 4 : 5), false);
        }
    }
}

// ============================================================== conduit ==
//
// A casing of the machine age that lies on the ground, ribbed, with a
// channel of light along its top. Pulses run along the channel, east and
// south, in the loop of eight frames of the decks of a station: where a
// pulse is depends on where it is along its run alone, so that two tiles
// agree in every frame. Where runs meet, a junction box with a lamp that
// blinks; an end has a terminal.

enum ConduitInk : uint8_t { kCCase = 1, kCDark, kCLight, kCGlass, kCGrime };

Inks conduit_inks(const Tint& t, int design) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    k.add(Ramp{});
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::metal, 0.500, 0.014, 245 + j, 0.85));
        k.add(ramp_of(t, Stuff::metal, 0.360, 0.018, 250 + j, 0.85));
    } else {
        k.add(ramp_of(t, Stuff::metal, 0.520, 0.020, 280 + j, 0.85));
        k.add(ramp_of(t, Stuff::metal, 0.370, 0.022, 285 + j, 0.85));
    }
    if (design == 1) k.add(ramp_of(t, Stuff::glow, 0.780, 0.130, 75));  // amber
    else k.add(world_of(t) == 0 ? ramp_of(t, Stuff::glow, 0.800, 0.110, 195) : ramp_of(t, Stuff::glow, 0.720, 0.150, 330));
    k.add(ramp_of(t, Stuff::dye, 0.300, 0.040, 220, 0.8));  // the glass of the channel, dark
    k.add(ramp_of(t, Stuff::gloom, 0.300, 0.020, 50, 0.8));  // grime
    return k;
}

struct Conduit {
    int w;     // the casing: its width (pixels: across a run from north to south, columns)
    int h;     // its height
    int rib;   // a rib every so many pixels
    int rows;  // the rows of the screen its top shows across a run from west to east
};

Conduit conduit_of(const LineCtx& c) {
    const int w = c.S.pick(6, 9, 12);
    return Conduit{w, c.S.pick(3, 4, 5), c.S.pick(4, 4, 4), c.rows(w)};
}

void conduit_geometry(LineCtx& c) {
    c.nx = c.T / 2;
    c.ny = c.S.pick(9, 14, 18);
}

// The light of the channel at a place `u` along a run: the pulses run on two
// pixels a frame at 32 (a phase a frame, eight phases to half a tile).
int pulse(const LineCtx& c, int u) {
    const int P = c.T / 2;
    const int uu = ((u % c.T) + c.T) % c.T;
    const int phase = uu * 8 / P;
    const int behind = ((c.frame - phase) % 8 + 8) % 8;
    static const int kTone[8] = {8, 7, 6, 4, 3, 3, 3, 3};
    return kTone[behind];
}

// The casing's top, seen from above: k across it (0 at the back or west) of the n rows or columns it shows, u along.
void casing_top(Pen& p, int gx, int gy, int k, int n, int u, const Conduit& q) {
    const LineCtx& c = p.c;
    const int mid = n / 2;
    const int ch = c.S.pick(1, 2, 2);  // the channel's width
    const bool channel = k >= mid - ch / 2 - (ch > 1 ? 0 : 0) && k < mid - ch / 2 + ch;
    const bool rib = (((u % q.rib) + q.rib) % q.rib) == 0;
    if (channel) {
        const int tone = pulse(c, u);
        p.put(gx, gy, q.h, tone >= 4 ? kCLight : kCGlass, tone >= 4 ? tone : 4);
        return;
    }
    int tone = k == 0 ? 7 : (k == n - 1 ? 3 : (k == mid - ch / 2 - 1 || k == mid - ch / 2 + ch ? 4 : 6));
    if (rib && k > 0 && k < n - 1) tone -= 1;
    uint8_t ramp = kCCase;
    // grime gathers along the low side of the casing, in patches along it (a powered conduit keeps no snow)
    const uint64_t run = spot(c, 81, ((u % c.T) + c.T) % c.T / c.S.pick(2, 3, 4), 0);
    if (c.weather >= 1 && k >= n - (c.weather == 1 ? 2 : 3) && (run & 3) < static_cast<uint64_t>(c.weather == 1 ? 1 : 2)) ramp = kCGrime, tone = 5;
    p.put(gx, gy, q.h, ramp, tone);
}

void conduit_run(Pen& p, bool vertical) {
    const LineCtx& c = p.c;
    const Conduit q = conduit_of(c);
    const int T = c.T, nx = c.nx, ny = c.ny;
    const int back = ny - q.rows / 2;
    if (!vertical) {
        for (int x = nx + 1; x < nx + T; ++x) {
            for (int k = 0; k < q.rows; ++k) casing_top(p, x, back + k, k, q.rows, x, q);
            // its front: ribbed, darker
            const bool rib = x % q.rib == 0;
            for (int z = q.h - 1; z >= 0; --z) p.put(x, back + q.rows - 1, z, kCDark, z == q.h - 1 ? 5 : (rib ? 2 : (z == 0 ? 3 : 4)));
        }
        return;
    }
    const int left = nx - q.w / 2;
    for (int gy = ny + 1; gy < ny + T; ++gy)
        for (int k = 0; k < q.w; ++k) casing_top(p, left + k, gy, k, q.w, gy, q);
}

void conduit_node(Pen& p, uint8_t mask, int variant, int /*pattern*/) {
    const LineCtx& c = p.c;
    const Conduit q = conduit_of(c);
    const int nx = c.nx, ny = c.ny;
    const int back = ny - q.rows / 2, left = nx - q.w / 2;
    const bool straight = straight_mask(mask);
    const bool ew = (mask & (kLineE | kLineW)) != 0 && straight;
    if (straight) {
        // the casing runs on through the node
        for (int d = -q.w / 2 - 1; d <= q.w / 2; ++d) {
            if (ew) {
                const int x = nx + d;
                for (int k = 0; k < q.rows; ++k) casing_top(p, x, back + k, k, q.rows, x, q);
                const bool rib = x % q.rib == 0;
                for (int z = q.h - 1; z >= 0; --z) p.put(x, back + q.rows - 1, z, kCDark, z == q.h - 1 ? 5 : (rib ? 2 : (z == 0 ? 3 : 4)));
            } else {
                const int gy = ny + d;
                for (int k = 0; k < q.w; ++k) casing_top(p, left + k, gy, k, q.w, gy, q);
            }
        }
        if (variant == 1) {
            // a coupling: a collar a size larger than the casing
            const int cw = c.S.pick(2, 3, 3), n = ew ? q.rows : q.w;
            for (int i = 0; i < cw; ++i)
                for (int k = -1; k <= n; ++k) {
                    const int tone = i == 0 ? 7 : (i == cw - 1 ? 3 : 5);
                    if (ew) p.put(nx - cw / 2 + i, back + k, q.h + 1, kCCase, k == -1 ? 7 : tone);
                    else p.put(left + k, ny - cw / 2 + i, q.h + 1, kCCase, k == -1 ? 7 : (k == q.w ? 3 : tone));
                }
            if (ew)
                for (int i = 0; i < cw; ++i)
                    for (int z = q.h; z >= 0; --z) p.put(nx - cw / 2 + i, back + q.rows, z, kCDark, i == 0 ? 5 : 3);
        } else if (variant == 2) {
            // a vent: slots across the top, dark, over the channel
            const int n = c.S.pick(2, 3, 4), across = ew ? q.rows : q.w;
            for (int s = 0; s < n; ++s)
                for (int k = 1; k < across - 1; ++k) {
                    const int a = (ew ? nx : ny) - n + 2 * s;
                    if (ew) p.put(a, back + k, q.h, kCDark, 2, false);
                    else p.put(left + k, a, q.h, kCDark, 2, false);
                }
        } else if (variant == 3) {
            // a panel on the side: a rectangle with a bar that fills and empties with the loop
            const int pw = c.S.pick(4, 5, 7), ph = c.S.pick(3, 3, 4);
            const int fill = 1 + (c.frame < 4 ? c.frame : 7 - c.frame) * (pw - 2) / 4;
            for (int i = 0; i < pw; ++i)
                for (int z = 0; z < ph; ++z) {
                    const bool rim = i == 0 || i == pw - 1 || z == 0 || z == ph - 1;
                    const bool lit = !rim && i <= fill && z == ph / 2;
                    if (ew) p.put(nx - pw / 2 + i, back + q.rows, z + 1, rim ? kCDark : (lit ? kCLight : kCGlass), rim ? 3 : (lit ? 7 : 3));
                    else p.put(left + q.w, ny - pw / 2 + i, q.h + 1 + z, rim ? kCDark : (lit ? kCLight : kCGlass), rim ? 3 : (lit ? 7 : 3));
                }
        }
        return;
    }
    // a junction box, or a terminal at an end
    const bool end = mask == kLineN || mask == kLineE || mask == kLineS || mask == kLineW;
    const int half = end ? q.w / 2 + c.S.pick(0, 1, 1) : q.w / 2 + c.S.pick(1, 2, 2);
    const int h = q.h + c.S.pick(1, 2, 2);
    const Rows r = node_rows(c, half);
    for (int gy = r.back; gy <= r.front; ++gy)
        for (int x = nx - half; x < nx + half; ++x) {
            const bool rim = x == nx - half || gy == r.back;
            const bool far = x == nx + half - 1 || gy == r.front;
            p.put(x, gy, h, kCCase, rim ? 7 : (far ? 4 : 6));
        }
    for (int z = h - 1; z >= 0; --z)
        for (int x = nx - half; x < nx + half; ++x) p.put(x, r.front, z, kCDark, x == nx - half ? 5 : (z == h - 1 ? 5 : (z == 0 ? 3 : 4)));
    // a strip of light along the back of its top, lit for half of the loop (rows of the screen from its back edge)
    const int lw = c.S.pick(3, 4, 6);
    const bool on = c.frame < 4;
    for (int i = 0; i < lw; ++i) p.put(nx - lw / 2 + i, r.back + c.S.pick(1, 2, 2), h, on ? uint8_t{kCLight} : uint8_t{kCGlass}, on ? (i == 0 ? 8 : 7) : 3, false);
}

// ================================================================ rails ==
//
// Two rails of iron on sleepers: a narrow track of a mine on bare sleepers,
// or a wider one on a bed of ballast. A track runs straight near the edges
// of its tiles and turns in a quarter circle inside a tile with two
// neighbouring sides; at a branch both curves leave the straight track; at
// a crossing the tracks cross; an end has a buffer stop (a beam across the
// track, striped where it faces the track).

enum RailsInk : uint8_t { kRlIron = 1, kRlRust, kRlSleeper, kRlSleeperWorn, kRlSleeperOld, kRlBallast, kRlStripe, kRlSnow, kRlNew };

Inks rails_inks(const Tint& t, int design) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    k.add(Ramp{});
    k.add(ramp_of(t, Stuff::metal, 0.580, 0.012, 245 + j, 1.0));
    k.add(ramp_of(t, Stuff::rust, 0.440, 0.080, 40 + j, 0.9));
    for (int w = 0; w < 3; ++w) {
        if (design == 1) k.add(ramp_of(t, Stuff::stone, 0.600 - 0.02 * w, 0.014, 70 + j, 0.9));  // sleepers of concrete
        else k.add(wood_ramp(t, w, -0.090));                                                     // of dark wood
    }
    k.add(world_of(t) == 0 ? ramp_of(t, Stuff::stone, 0.600, 0.018, 250 + j, 0.9) : ramp_of(t, Stuff::stone, 0.580, 0.026, 60 + j, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.720, 0.130, 80, 0.9));  // the stripes of a buffer stop
    k.add(snow_ramp(t));
    k.add(design == 1 ? ramp_of(t, Stuff::stone, 0.720, 0.010, 85 + j, 0.9) : wood_ramp(t, 0, -0.02));  // a new sleeper
    return k;
}

struct Track {
    int g;     // gauge: from the middle of one rail to the middle of the other
    int rw;    // a rail's width
    int sp;    // a sleeper every so many pixels
    int st;    // a sleeper's width
    int sl;    // its length
    int bed;   // the width of the ballast (0: none)
    int band;  // the track runs straight this far from the edges of a tile
};

Track track_of(const LineCtx& c) {
    const Scale& S = c.S;
    const bool ballast = c.design == 1;
    Track t;
    t.g = ballast ? S.pick(8, 12, 14) : S.pick(6, 10, 12);
    t.rw = S.pick(1, 2, 2);
    t.sp = S.pick(4, 6, 8);
    t.st = S.pick(2, 3, 4);
    t.sl = t.g + S.pick(4, 6, 8);
    t.bed = ballast ? std::min(t.sl + S.pick(2, 2, 4), c.T - 2 * c.R) : 0;
    t.band = c.R + 1;
    return t;
}

void rails_geometry(LineCtx& c) {
    c.nx = c.T / 2;
    c.ny = c.T / 2;
}

// What lies under the rails at a pixel: the ballast, where the track has a
// bed, `across` being the distance from the track's middle line, in pixels
// of the screen, of which `scale` show a pixel of the ground across the
// track (1 across a track from north to south, a half across one from west
// to east: see across_scale); and a sleeper, if `sleeper` is 0 or more (its
// row, counted from its lit edge).
void track_under(Pen& p, int x, int y, double across, double scale, int sleeper, const Track& t) {
    const LineCtx& c = p.c;
    // (the bed and a sleeper reach as far as the middle of a pixel where their end lies on it: so a sleeper that is half as
    // long on the screen still sticks out a row beyond each rail)
    const double a = std::fabs(across), bed = t.bed / 2.0 * scale + 1e-6, sl = t.sl / 2.0 * scale + 1e-6;
    if (t.bed > 0 && a < bed) {
        const uint64_t s = spot(c, 91, x, y);
        const int tone = (s & 7) == 0 ? 6 : ((s & 7) == 1 ? 3 : ((s & 3) == 2 ? 4 : 5));
        // under snow, a stone shows here and there
        if (c.snowy) p.put(x, y, 0, (s & 15) == 0 ? uint8_t{kRlBallast} : uint8_t{kRlSnow}, (s & 15) == 0 ? 4 : (a > bed - 1 ? 6 : 7), false);
        else p.put(x, y, 0, kRlBallast, tone, false);
    }
    if (sleeper < 0 || a >= sl) return;
    int tone = sleeper == 0 ? 6 : (sleeper == t.st - 1 ? 3 : 5);
    if (a > sl - 1) tone -= 1;
    uint8_t ramp = static_cast<uint8_t>(kRlSleeper + std::clamp(c.weather, 0, 2));
    // snow lies on the sleepers, its far edge in shade
    if (c.snowy) ramp = kRlSnow, tone = sleeper == t.st - 1 ? 5 : (sleeper == 0 ? 8 : 7);
    p.put(x, y, 0, ramp, tone, false);
}

// A rail at a pixel, if there is one: `across` and `scale` as above (where
// the rails lie across the track goes by the scale; how wide a rail is, in
// pixels of the screen, does not). The half of a rail that faces the light
// (the upper left) is lit: the half where (across - the rail's middle) * lit
// < 0.
void track_rails(Pen& p, int x, int y, double across, double scale, double lit, const Track& t) {
    const LineCtx& c = p.c;
    for (const int side : {-1, 1}) {
        const double r = across - side * t.g / 2.0 * scale;  // from the middle of this rail
        if (std::fabs(r) >= (t.rw == 1 ? 0.56 : t.rw / 2.0)) continue;
        const bool lit_half = t.rw == 1 || r * lit < 0;
        uint8_t ramp = kRlIron;
        if (c.weather >= 1 && !lit_half && (spot(c, 93, x, y) & 3) < static_cast<uint64_t>(c.weather)) ramp = kRlRust;
        p.put(x, y, 1, ramp, t.rw == 1 ? 6 : (lit_half ? 7 : 4));
    }
}

// How many pixels of the screen show a pixel of the ground across a track
// that runs from north to south (`vertical`), or from west to east.
double across_scale(const LineCtx& c, bool vertical) { return vertical ? 1.0 : c.V.rows_back(1.0); }

// ... across a curve, where it runs along a radius whose way on the screen is (dx, dy), d long.
double across_scale(const LineCtx& c, double dx, double dy, double d) {
    const double back = c.V.run_of_rows(dy);
    return d / std::sqrt(dx * dx + back * back);
}

// The row of a sleeper that a pixel lies in, `u` pixels along a straight
// track from the edge of its tile; -1 between sleepers. A sleeper lies
// across every edge, and every `sp` pixels from there.
int sleeper_row(int u, const Track& t) {
    const int row = ((u + t.st / 2) % t.sp + t.sp) % t.sp;
    return row < t.st ? row : -1;
}

// The quarter circle that joins two neighbouring sides: its centre, its
// radius, and the quarter it spans (the signs of x - cx and y - cy on it).
struct Curve {
    double cx, cy, rho;
    int sx, sy;
};

Curve curve_of(const LineCtx& c, const Track& t, uint8_t pair) {
    const double D = t.band, T = c.T;
    const double rho = c.nx - D;
    switch (pair) {
        case kLineN | kLineE: return {T - D, D, rho, -1, 1};
        case kLineE | kLineS: return {T - D, T - D, rho, -1, -1};
        case kLineS | kLineW: return {D, T - D, rho, 1, -1};
        default: return {D, D, rho, 1, 1};  // W and N
    }
}

// The straight track within `band` of the edge between this tile and the
// next one (east, or south): what lies under the rails, or the rails.
void rails_band(Pen& p, bool vertical, bool under) {
    const LineCtx& c = p.c;
    const Track t = track_of(c);
    const int T = c.T;
    const double scale = across_scale(c, vertical);
    for (int u = T - t.band; u < T + t.band; ++u)
        for (int v = 0; v < T; ++v) {
            const double across = v + 0.5 - c.nx;
            const int x = vertical ? v : u, y = vertical ? u : v;
            if (under) track_under(p, x, y, across, scale, sleeper_row(u, t), t);
            else track_rails(p, x, y, across, scale, 1, t);
        }
}

void rails_run(Pen& p, bool vertical) {
    rails_band(p, vertical, true);
    rails_band(p, vertical, false);
}

void rails_node(Pen& p, uint8_t mask, int variant, int /*pattern*/) {
    const LineCtx& c = p.c;
    const Track t = track_of(c);
    const int T = c.T, nx = c.nx, ny = c.ny, B = t.band;
    const bool ns = (mask & kLineN) && (mask & kLineS), ew = (mask & kLineE) && (mask & kLineW);
    const bool end = mask == kLineN || mask == kLineE || mask == kLineS || mask == kLineW;
    // the curves: of a corner, or both curves that leave a straight track at a branch
    std::vector<uint8_t> curves;
    const auto curve_if = [&](uint8_t pair) {
        if ((mask & pair) == pair) curves.push_back(pair);
    };
    if (!ns && !ew && !end) curve_if(mask);
    if (ns && !ew) {
        curve_if(kLineN | kLineE), curve_if(kLineE | kLineS);
        curve_if(kLineS | kLineW), curve_if(kLineW | kLineN);
    }
    if (ew && !ns) {
        curve_if(kLineN | kLineE), curve_if(kLineW | kLineN);
        curve_if(kLineE | kLineS), curve_if(kLineS | kLineW);
    }
    // the straight parts in the node's region (from `from` to `to` along the track)
    const auto straight_part = [&](bool vertical, int from, int to, bool under) {
        const double scale = across_scale(c, vertical);
        for (int u = from; u < to; ++u)
            for (int v = B; v < T - B; ++v) {
                const double across = v + 0.5 - nx;
                const int x = vertical ? v : u, y = vertical ? u : v;
                if (under) track_under(p, x, y, across, scale, sleeper_row(u, t), t);
                else track_rails(p, x, y, across, scale, 1, t);
            }
    };
    const auto curve_part = [&](uint8_t pair, bool under) {
        const Curve k = curve_of(c, t, pair);
        // its sleepers lie along radii, evenly over the quarter
        const double arc = k.rho * detmath::kPi / 2;
        const int n = std::max(1, static_cast<int>(arc / t.sp + 0.5));
        for (int y = B; y < T - B; ++y)
            for (int x = B; x < T - B; ++x) {
                const double dx = x + 0.5 - k.cx, dy = y + 0.5 - k.cy;
                if (dx * k.sx < 0 || dy * k.sy < 0) continue;
                const double d = std::sqrt(dx * dx + dy * dy);
                const double across = d - k.rho;  // positive away from the centre
                const double scale = d > 0 ? across_scale(c, dx, dy, d) : 1.0;
                if (!under) {
                    track_rails(p, x, y, across, scale, (dx + dy) < 0 ? -1 : 1, t);
                    continue;
                }
                int row = -1;
                for (int s = 0; s < n && row < 0; ++s) {
                    // the radius at (s + 1/2) / n of the quarter, from the first side (along x) to the second
                    const double turn = (s + 0.5) / (4.0 * n);
                    const double ux = k.sx * detmath::cos_turns(turn), uy = k.sy * detmath::sin_turns(turn);
                    const double along = dx * ux + dy * uy, side = dx * uy - dy * ux;
                    if (std::fabs(along - k.rho) < t.sl / 2.0 * across_scale(c, ux, uy, 1.0) && std::fabs(side) < t.st / 2.0)
                        row = std::clamp(static_cast<int>(side * k.sx * k.sy + t.st / 2.0), 0, t.st - 1);
                }
                track_under(p, x, y, across, scale, row, t);
            }
    };
    // what lies under the rails first: the ballast and the sleepers; then the rails
    for (const bool under : {true, false}) {
        for (const uint8_t pair : curves) curve_part(pair, under);
        if (ns) straight_part(true, B, T - B, under);
        if (ew) straight_part(false, B, T - B, under);
        if (mask == kLineN) straight_part(true, B, ny + (under ? t.st : 1), under);
        if (mask == kLineS) straight_part(true, ny - (under ? t.st : 1), T - B, under);
        if (mask == kLineW) straight_part(false, B, nx + (under ? t.st : 1), under);
        if (mask == kLineE) straight_part(false, nx - (under ? t.st : 1), T - B, under);
    }
    if (end) {
        // a buffer stop: a beam across the track at the node, striped on the face the track comes up to
        const bool across_ns = mask == kLineN || mask == kLineS;
        const int h = c.S.pick(3, 3, 4), d = c.S.pick(2, 2, 3);
        // (a beam that lies from north to south shows half as many rows as it is long, and must leave room above its
        // north end for its height)
        const int long_half = t.g / 2 + c.S.pick(2, 2, 3);
        const int half = across_ns ? long_half : std::min(c.rows(2 * long_half) / 2, ny - c.R - h);
        for (int z = 0; z <= h; ++z)
            for (int i = -half; i < half; ++i)
                for (int k = 0; k < d; ++k) {
                    const int gx = across_ns ? nx + i : nx - d / 2 + k, gy = across_ns ? ny - d / 2 + k : ny + i;
                    const bool topz = z == h;
                    const bool front = across_ns ? k == d - 1 : i == half - 1;
                    if (!topz && !front) continue;
                    int tone = topz ? 6 : (z == 0 ? 3 : 4);
                    if (!across_ns && !topz && k == 0) tone = 5;
                    uint8_t ramp = static_cast<uint8_t>(kRlSleeper + std::clamp(c.weather, 0, 2));
                    if (!topz && mask == kLineS && ((i + z + 64) / c.S.pick(2, 2, 3)) % 2 == 0) ramp = kRlStripe, tone = 6;
                    if (topz && c.snowy) ramp = kRlSnow, tone = 7;
                    p.put(gx, gy, z, ramp, tone);
                }
        return;
    }
    if (variant == 0 || !(ns || ew)) return;
    // the fittings of a straight track
    if (variant == 1) {
        // a joint: fishplates bolted to both rails, on their outer sides
        const int len = c.S.pick(3, 4, 6);
        const int g = ns ? t.g / 2 : static_cast<int>(std::lround(c.V.rows_back(t.g / 2.0)));  // the middle of a rail, from that of the track
        for (const int side : {-1, 1})
            for (int i = 0; i < len; ++i) {
                const int a = (ns ? ny : nx) - len / 2 + i;
                const int b = (ns ? nx : ny) + (side < 0 ? -g - (t.rw + 1) / 2 : g + t.rw / 2);
                const bool bolt = len > 3 ? (i == 1 || i == len - 2) : i == 1;
                if (ns) p.put(b, a, 1, kRlIron, bolt ? 8 : 5);
                else p.put(a, b, 1, kRlIron, bolt ? 8 : 5);
            }
    } else if (variant == 2) {
        // a lever stand beside the track (west of it, or south): a small box with a lever up from it
        const int bw = c.S.pick(2, 3, 3), bh = c.S.pick(2, 3, 4), lv = c.S.pick(3, 4, 6);
        const int gx = ns ? std::max(c.R, nx - t.g / 2 - 2 - bw) : nx - bw / 2;
        const int gy = ns ? ny : std::min(ny + c.rows(t.g / 2 + 2), T - 2 - (bh + lv + 2) / 5);
        for (int z = 0; z < bh; ++z)
            for (int i = 0; i < bw; ++i) p.put(gx + i, gy, z, kRlSleeper, i == 0 ? 6 : 4);
        for (int i = 0; i < bw; ++i) p.put(gx + i, gy, bh, kRlSleeper, 7);
        for (int z = bh; z < bh + lv; ++z) p.put(gx + bw / 2 + (z - bh) / 3, gy, z, kRlIron, 6);
        p.put(gx + bw / 2 + (lv - 1) / 3, gy, bh + lv, kRlStripe, 7);
    } else {
        // a sleeper of new wood among the old ones
        const int a = (ns ? ny : nx) - t.st / 2, sl = ns ? t.sl : c.rows(t.sl);  // (its length across: columns, or rows)
        for (int i = 0; i < t.st; ++i)
            for (int k = -sl / 2; k < sl - sl / 2; ++k) {
                const int x = ns ? nx + k : a + i, y = ns ? a + i : ny + k;
                const uint8_t r = p.at(x, y).ramp;
                if (r >= kRlSleeper && r <= kRlSleeperOld) p.screen(x, y, kRlNew, i == 0 ? 6 : (i == t.st - 1 ? 4 : 5));
            }
    }
}

}  // namespace

Inks pipe_line_inks(const Tint& t, int design) { return pipe_inks(t, design); }
Inks conduit_line_inks(const Tint& t, int design) { return conduit_inks(t, design); }

const KindDef& pipe_kind() {
    static const KindDef k{{"pipe", "a round pipe on low brackets, with fittings where it turns; iron, or copper that turns green", {"iron", "copper"},
                            {"a flange with bolts", "a valve with a hand wheel", "a valve with a lever"}, 1, false},
                           pipe_inks, pipe_geometry, pipe_run, pipe_node};
    return k;
}

const KindDef& conduit_kind() {
    static const KindDef k{{"conduit", "a ribbed conduit of the machine age with pulses of light running along it", {"cyan", "amber"},
                            {"a coupling", "a vent", "a panel with a bar that fills and empties"}, kLineFrames, false},
                           conduit_inks, conduit_geometry, conduit_run, conduit_node};
    return k;
}

const KindDef& rails_kind() {
    static const KindDef k{{"rails", "a track of two rails on sleepers: a narrow one of a mine, or one on a bed of ballast", {"mine", "ballast"},
                            {"fishplates at a joint", "a lever stand", "a new sleeper"}, 1, false},
                           rails_inks, rails_geometry, rails_run, rails_node};
    return k;
}

}  // namespace spritegen::tiles::line_detail

namespace spritegen::tiles {

LineSection line_section(std::string_view kind, int tile) {
    using namespace line_detail;
    LineCtx c;
    c.T = tile <= 16 ? 16 : (tile <= 24 ? 24 : 32);
    c.S = Scale{c.T};
    LineSection out;
    if (kind == "pipe") {
        pipe_geometry(c);
        const Pipe q = pipe_of(c);
        out.half = q.r, out.height = q.zc, out.round = true;
    } else if (kind == "conduit") {
        conduit_geometry(c);
        const Conduit q = conduit_of(c);
        out.half = q.w / 2.0, out.height = q.h, out.round = false;
        out.west = -(q.w / 2), out.east = out.west + q.w;
        out.north = -(q.rows / 2), out.south = out.north + q.rows;
    } else {
        return out;
    }
    out.nx = c.nx, out.ny = c.ny;
    return out;
}

}  // namespace spritegen::tiles
