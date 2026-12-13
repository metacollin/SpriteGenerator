// Tile generator: poles with wires (see lines.hpp), drawn whole like the
// buildings, and cut into the tiles of a layer of their own when a map is
// baked (see sheets.hpp).
//
// A pole is a round post of wood about seven tiles high on the screen,
// lit on its west side, with pegs to climb by. Near its top a cross-arm lies
// across the line; an insulator stands on each end of the arm and one on
// the pole's top, small pins of glass, and from each a wire runs to the same
// insulator of the next pole. A wire hangs in a catenary (a parabola is near
// enough for so little sag). The poles stand where the map has them, on the
// ground of their tiles, and are seen in the view of what stands, as the
// lines are (see lines_internal.hpp): their height in full, the arm half as
// deep as it is long where it lies from north to south; the span and the sag
// of a wire go by its length on the screen. The light is the view's: what
// stands z pixels up casts its shadow on the ground 0.4 z to the right and
// 0.2 z down on the screen, in two steps.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "lines_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/lines.hpp"
#include "spritegen/tiles/paint.hpp"
#include "spritegen/tiles/scenes.hpp"
#include "spritegen/tiles/staged.hpp"

namespace spritegen::tiles {

namespace {

enum PoleInk : uint8_t { kPoClear, kPoWood, kPoWoodWorn, kPoWoodOld, kPoArm, kPoGlass, kPoWire, kPoPeg, kPoSnow };

Inks pole_inks(const Tint& t) {
    Inks k;
    k.add(Ramp{});
    for (int w = 0; w < 3; ++w) k.add(line_detail::wood_ramp(t, w, -0.06));
    k.add(line_detail::wood_ramp(t, 1, -0.02));
    k.add(ramp_of(t, Stuff::ice, 0.780, 0.045, 165, 0.8));  // glass, a little green
    k.add(ramp_of(t, Stuff::metal, 0.240, 0.010, 250, 0.7));
    k.add(ramp_of(t, Stuff::metal, 0.420, 0.012, 250, 0.8));
    k.add(line_detail::snow_ramp(t));
    return k;
}

// The sizes of a pole on tiles of T pixels.
struct Pole {
    int T;
    int h;     // the height of the pole
    int w;     // its width
    int arm;   // half the length of the cross-arm
    int arm_z; // the height of the arm
    int ins;   // the height of an insulator
};

Pole pole_of(int T) {
    const Scale S{T};
    return Pole{T, S.px(216), S.pick(3, 4, 5), S.px(20), S.px(200), S.pick(2, 3, 4)};
}

using building_detail::Projection;
using building_detail::V3;

// Where a pole stands: the middle of its tile, in pixels of the map.
struct Foot {
    int x, y;
};
Foot foot_of(const std::pair<int, int>& site, int T) { return {site.first * T + T / 2, site.second * T + T / 2}; }

// A point of the scene: x across and y the row of the ground under it, in pixels of the map; z up.
struct P3 {
    double x, y, z;
};

// The view a pole is seen in: that of what stands, anchored at the front edge of its tile; or the first view.
Projection view_of(const Foot& f, int T, bool first_view) {
    return first_view ? building_detail::hall_view() : building_detail::standing_view(static_cast<double>((f.y / T + 1) * T));
}

// Where a point shows on the screen: its column, its row.
double screen_row(const Projection& V, const P3& p) { return V.row(V3{p.x, V.ground(p.x, p.y).y, p.z}); }
// Where its shadow falls: the column, and the row of the ground.
P3 shadow_of(const Projection& V, const P3& p) {
    const V3 s = V.shadow(V3{p.x, V.ground(p.x, p.y).y, p.z});
    return P3{s.x, V.row(s), 0.0};
}

// The three places a pole holds its wires: the ends of the arm (the arm lies
// across the line, (ax, ay) its direction on the ground), and the top.
std::vector<P3> holds(const Projection& V, const Foot& f, const Pole& q, double ax, double ay) {
    const double back = V.rows_back(ay * (q.arm - 1));
    return {P3{f.x - ax * (q.arm - 1), f.y - back, static_cast<double>(q.arm_z + q.ins)},
            P3{static_cast<double>(f.x), static_cast<double>(f.y), static_cast<double>(q.h + q.ins)},
            P3{f.x + ax * (q.arm - 1), f.y + back, static_cast<double>(q.arm_z + q.ins)}};
}

// The direction across the line at a pole: square to the way from the pole before it to the one after it.
void across(const std::vector<Foot>& feet, std::size_t k, double& ax, double& ay) {
    const Foot& a = feet[k == 0 ? 0 : k - 1];
    const Foot& b = feet[k + 1 < feet.size() ? k + 1 : k];
    double dx = b.x - a.x, dy = b.y - a.y;
    const double len = std::sqrt(dx * dx + dy * dy);
    if (len == 0) dx = 1, dy = 0;
    else dx /= len, dy /= len;
    ax = -dy, ay = dx;
}

// A board for the poles of a map: ink, and the steps of the shadow.
struct Sky {
    int w, h;
    Canvas ink;
    Grid shade;
    Sky(int w_, int h_) : w(w_), h(h_), ink(w_, h_, Ink{kPoClear, 0, 0}, false), shade(w_, h_) {}
    void put(int x, int y, uint8_t ramp, int tone) {
        if (x >= 0 && y >= 0 && x < w && y < h) ink.px[static_cast<std::size_t>(y) * w + x] = Ink{ramp, Canvas::moved(tone, 0), 1};
    }
    void dark(int x, int y, uint8_t step) {
        if (x >= 0 && y >= 0 && x < w && y < h) shade.at(x, y) = std::max(shade.at(x, y), step);
    }
};

// Every pixel of a line on the screen from a to b, once.
template <class F>
void plot(double x0, double y0, double x1, double y1, F f) {
    const int n = static_cast<int>(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)) * 2) + 2;
    int px = 1 << 30, py = 1 << 30;
    for (int s = 0; s <= n; ++s) {
        const double t = static_cast<double>(s) / n;
        const int x = static_cast<int>(std::floor(x0 + (x1 - x0) * t + 0.5)), y = static_cast<int>(std::floor(y0 + (y1 - y0) * t + 0.5));
        if (x == px && y == py) continue;
        f(x, y);
        px = x, py = y;
    }
}

}  // namespace

std::vector<std::pair<int, int>> pole_sites(const PoleLine& line, int tile) {
    (void)tile;
    std::vector<std::pair<int, int>> out;
    for (std::size_t k = 0; k + 1 < line.points.size(); ++k) {
        const auto [x0, y0] = line.points[k];
        const auto [x1, y1] = line.points[k + 1];
        const double len = std::sqrt(static_cast<double>((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)));
        // a pole every six tiles or so, evenly along the stretch
        const int n = std::max(1, static_cast<int>(len / 6.0 + 0.5));
        for (int s = 0; s <= n; ++s) {
            const int x = x0 + static_cast<int>(std::floor((x1 - x0) * static_cast<double>(s) / n + 0.5));
            const int y = y0 + static_cast<int>(std::floor((y1 - y0) * static_cast<double>(s) / n + 0.5));
            if (out.empty() || out.back() != std::make_pair(x, y)) out.push_back({x, y});
        }
    }
    if (line.points.size() == 1) out.push_back(line.points[0]);
    return out;
}

bool check_poles(const PoleLine& line, int W, int H, std::string& error) {
    if (line.points.size() < 2) {
        error = "a line of poles has two points at least";
        return false;
    }
    for (const auto& [i, j] : line.points)
        if (i < 0 || j < 0 || i >= W || j >= H) {
            error = "the point " + std::to_string(i) + ", " + std::to_string(j) + " of a line of poles does not lie on the map of " + std::to_string(W) + " x " +
                    std::to_string(H) + " tiles";
            return false;
        }
    for (std::size_t k = 0; k + 1 < line.points.size(); ++k)
        if (line.points[k] == line.points[k + 1]) {
            error = "a line of poles has the point " + std::to_string(line.points[k].first) + ", " + std::to_string(line.points[k].second) + " twice in a row";
            return false;
        }
    return true;
}

Image draw_poles(const std::vector<PoleLine>& lines, int W, int H, const Tint& tint, uint64_t map_seed, int weather, int tile, bool first_view) {
    const int T = is_tile_size(tile) ? tile : 32;
    const Pole q = pole_of(T);
    const Inks inks = pole_inks(tint);
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";
    const uint8_t wood = static_cast<uint8_t>(kPoWood + std::clamp(weather, 0, 2));
    Sky sky(W * T, H * T);
    struct Stand {
        Foot f;
        double ax, ay;
        uint64_t id;
        Projection V;
    };
    std::vector<Stand> stands;
    struct Span {
        P3 a, b;
        Projection V;  // that of the pole nearer the viewer
    };
    std::vector<Span> spans;
    for (std::size_t l = 0; l < lines.size(); ++l) {
        const std::vector<std::pair<int, int>> sites = pole_sites(lines[l], T);
        std::vector<Foot> feet;
        for (const auto& s : sites) feet.push_back(foot_of(s, T));
        std::vector<std::vector<P3>> held;
        std::vector<Projection> views;
        for (std::size_t k = 0; k < feet.size(); ++k) {
            double ax = 1, ay = 0;
            across(feet, k, ax, ay);
            views.push_back(view_of(feet[k], T, first_view));
            stands.push_back({feet[k], ax, ay, mix64(map_seed ^ mix64(salt("pole") + l * 0x10001ull + k)), views.back()});
            held.push_back(holds(views.back(), feet[k], q, ax, ay));
        }
        for (std::size_t k = 0; k + 1 < feet.size(); ++k)
            for (int w = 0; w < 3; ++w)
                spans.push_back({held[k][static_cast<std::size_t>(w)], held[k + 1][static_cast<std::size_t>(w)], views[feet[k + 1].y > feet[k].y ? k + 1 : k]});
    }
    const auto sag = [&](const Span& s, double t) {
        const double dx = s.b.x - s.a.x, dy = s.b.y - s.a.y;
        const double len = std::sqrt(dx * dx + dy * dy);
        const double drop = len * 0.045;
        return P3{s.a.x + dx * t, s.a.y + dy * t, s.a.z + (s.b.z - s.a.z) * t - 4 * drop * t * (1 - t)};
    };
    // the shadows first, on the ground: the poles' (a core two pixels wide and a fringe), the wires' (a thin line, a fringe beside it)
    for (const Stand& s : stands) {
        const P3 top = shadow_of(s.V, P3{static_cast<double>(s.f.x), static_cast<double>(s.f.y), static_cast<double>(q.h)});
        plot(s.f.x, s.f.y, top.x, top.y, [&](int x, int y) {
            for (int k = 0; k < std::max(1, q.w / 2); ++k) sky.dark(x + k, y, 2);
            sky.dark(x + std::max(1, q.w / 2), y, 1);
            sky.dark(x, y + 1, 1);
        });
    }
    for (const Span& s : spans) {
        const P3 a = sag(s, 0), b = sag(s, 1);
        const int n = static_cast<int>(std::max(std::fabs(b.x - a.x), std::fabs(b.y - a.y))) + 2;
        for (int k = 0; k < n; ++k) {
            const P3 p0 = shadow_of(s.V, sag(s, static_cast<double>(k) / n)), p1 = shadow_of(s.V, sag(s, static_cast<double>(k + 1) / n));
            plot(p0.x, p0.y, p1.x, p1.y, [&](int x, int y) {
                sky.dark(x, y, 2);
                sky.dark(x + 1, y + 1, 1);
            });
        }
    }
    // the poles, from the back to the front
    std::stable_sort(stands.begin(), stands.end(), [](const Stand& a, const Stand& b) { return a.f.y < b.f.y; });
    const int left = -(q.w / 2);
    for (const Stand& s : stands) {
        const Projection& V = s.V;
        const int x0 = s.f.x + left, y = s.f.y;
        // the row of the screen where a point of the pole z up shows
        const auto up = [&](double z) { return static_cast<int>(std::lround(screen_row(V, P3{static_cast<double>(s.f.x), static_cast<double>(y), z}))); };
        for (int z = 0; z < q.h; ++z)
            for (int k = 0; k < q.w; ++k) {
                // round: lit on its west side, in shade on its east side, a dark edge there
                int tone = k == 0 ? 6 : (k + 1 == q.w ? 2 : (k == 1 ? 6 : (k + 2 == q.w ? 4 : 5)));
                if (z == 0) tone -= 1;
                if (((s.id >> (z % 61)) & 1) && (z * 7 + k) % 23 == 0) tone -= 1;  // the grain
                sky.put(x0 + k, up(z), wood, tone);
            }
        // its top, cut flat and lit
        for (int k = 0; k < q.w; ++k) sky.put(x0 + k, up(q.h), snowy ? uint8_t{kPoSnow} : wood, snowy ? 8 : (k + 1 == q.w ? 5 : 7));
        // pegs to climb by, from a man's height up, on alternate sides
        const int peg0 = Scale{T}.px(64), step = Scale{T}.px(14);
        for (int z = peg0, side = 0; z < q.arm_z - step / 2; z += step, side ^= 1) {
            const int px = side ? x0 + q.w : x0 - 1;
            sky.put(px, up(z), kPoPeg, side ? 3 : 6);
            if (T > 16) sky.put(side ? px + 1 : px - 1, up(z), kPoPeg, side ? 3 : 6);
        }
        // the cross-arm, across the line, at its height: a beam with a lit top and a dark underside, and a brace under it
        const int thick = Scale{T}.pick(2, 2, 3);
        const double arm = V.rows_back(s.ay * q.arm), arm_half = V.rows_back(s.ay * (q.arm / 2)), arm_up = V.rows_up(q.arm_z);
        plot(s.f.x - s.ax * q.arm, y - arm - arm_up, s.f.x + s.ax * q.arm, y + arm - arm_up, [&](int x, int yy) {
            for (int k = 0; k < thick; ++k) sky.put(x, yy + k, kPoArm, k == 0 ? 7 : (k + 1 == thick ? 3 : 5));
        });
        const int brace = Scale{T}.px(10);
        plot(s.f.x + left - 1, y - arm_up + thick + brace, s.f.x - s.ax * (q.arm / 2) + left, y - arm_half - arm_up + thick, [&](int x, int yy) {
            sky.put(x, yy, kPoArm, 4);
        });
        // the insulators: pins of glass on the ends of the arm and on the top, each a little stack of sheds
        for (const P3& h : holds(V, s.f, q, s.ax, s.ay)) {
            const int hx = static_cast<int>(std::floor(h.x + 0.5)), hy = static_cast<int>(std::floor(screen_row(V, h) + 0.5));
            for (int k = 0; k < q.ins; ++k) {
                const bool shed = T > 16 && k % 2 == 1;
                if (shed) sky.put(hx - 1, hy + k, kPoGlass, 7);
                sky.put(hx, hy + k, kPoGlass, k == 0 ? 8 : 6);
                if (T > 16) sky.put(hx + 1, hy + k, kPoGlass, shed ? 4 : 5);
            }
        }
    }
    // the wires, over everything
    for (const Span& s : spans) {
        const P3 a = sag(s, 0), b = sag(s, 1);
        const int n = static_cast<int>(std::max(std::fabs(b.x - a.x), std::fabs(b.y - a.y))) + 2;
        for (int k = 0; k < n; ++k) {
            const P3 p0 = sag(s, static_cast<double>(k) / n), p1 = sag(s, static_cast<double>(k + 1) / n);
            plot(p0.x, screen_row(s.V, p0), p1.x, screen_row(s.V, p1), [&](int x, int y) { sky.put(x, y, kPoWire, 3); });
        }
    }
    // the picture: the ink smoothed as a building's, over its shadow
    const Image ink = render(sky.ink, inks, sprite_smoothing(T));
    Image out;
    out.resize(sky.w, sky.h);
    const uint32_t colour = thing_shadow(tint) & 0x00FFFFFFu;
    for (int y = 0; y < sky.h; ++y)
        for (int x = 0; x < sky.w; ++x) {
            const uint8_t st = sky.shade.get(x, y);
            if (st) out.set(x, y, colour | (static_cast<uint32_t>(st == 2 ? 92 : 46) << 24));
        }
    over(out, ink);
    return out;
}

std::vector<Box> pole_keep_out(const std::vector<PoleLine>& lines, int tile) {
    const int T = is_tile_size(tile) ? tile : 32;
    const Pole q = pole_of(T);
    std::vector<Box> out;
    for (const PoleLine& line : lines) {
        const std::vector<std::pair<int, int>> sites = pole_sites(line, T);
        std::vector<Foot> feet;
        for (const auto& s : sites) feet.push_back(foot_of(s, T));
        for (std::size_t k = 0; k < feet.size(); ++k) {
            // the pole and its arm, from its foot to above its top
            const Foot& f = feet[k];
            out.push_back({f.x - q.arm - 2, f.y - q.h - 2 * q.ins, f.x + q.arm + 2, f.y + T / 4});
            if (k + 1 == feet.size()) continue;
            // the wires to the next pole: what they span on the screen, with their sag
            const Foot& g = feet[k + 1];
            const int span = static_cast<int>(std::sqrt(static_cast<double>((g.x - f.x) * (g.x - f.x) + (g.y - f.y) * (g.y - f.y))));
            out.push_back({std::min(f.x, g.x) - q.arm, std::min(f.y, g.y) - q.h - 2 * q.ins, std::max(f.x, g.x) + q.arm,
                           std::max(f.y, g.y) - q.arm_z + q.arm + span / 10 + 2});
        }
    }
    return out;
}

}  // namespace spritegen::tiles
