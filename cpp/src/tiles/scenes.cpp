#include "spritegen/tiles/scenes.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <utility>
#include <vector>

#include "spritegen/tiles/automata.hpp"

namespace spritegen::tiles {

TileKey key_at(const Scene& sc, int i, int j, uint64_t seed, int frame) {
    TileKey k;
    k.c[0] = sc.get(i, j);
    k.c[1] = sc.get(i + 1, j);
    k.c[2] = sc.get(i, j + 1);
    k.c[3] = sc.get(i + 1, j + 1);
    k.variant = static_cast<uint8_t>(pick_variant(seed * 7151 + static_cast<uint64_t>(j) * 613 + i));
    k.frame = static_cast<uint8_t>(frame);
    return k;
}

Image assemble(TileSet& ts, const Scene& sc, int frame) {
    const int T = ts.c.T;
    Image img;
    img.resize(sc.W * T, sc.H * T);
    for (int j = 0; j < sc.H; ++j)
        for (int i = 0; i < sc.W; ++i) blit(img, ts.tile(key_at(sc, i, j, ts.c.seed, frame)).img, i * T, j * T);
    return img;
}

Image render_whole(TileSet& ts, const Scene& sc, int frame) {
    const int T = ts.c.T, W = sc.W * T, H = sc.H * T;
    std::vector<uint8_t> layer(static_cast<std::size_t>(W) * H), shade(layer.size()), deco(layer.size());
    std::vector<uint32_t> ids(layer.size());
    for (int j = 0; j < sc.H; ++j)
        for (int i = 0; i < sc.W; ++i) {
            const TileKey k = key_at(sc, i, j, ts.c.seed, frame);
            const TileData& t = ts.tile(k);
            for (int y = 0; y < T; ++y)
                for (int x = 0; x < T; ++x) {
                    const std::size_t g = static_cast<std::size_t>(j * T + y) * W + i * T + x;
                    layer[g] = t.layer[static_cast<std::size_t>(y) * T + x];
                    shade[g] = t.shade[static_cast<std::size_t>(y) * T + x];
                    deco[g] = t.deco[static_cast<std::size_t>(y) * T + x];
                    ids[g] = k.id();
                }
        }
    Image img;
    img.resize(W, H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const std::size_t g = static_cast<std::size_t>(y) * W + x;
            const auto at = [&](int dx, int dy) -> int {
                return layer[static_cast<std::size_t>(std::clamp(y + dy, 0, H - 1)) * W + std::clamp(x + dx, 0, W - 1)];
            };
            const uint8_t fs = ts.rim(layer[g], shade[g], ts.c.seed + 31ULL * (x % T) + 977ULL * (y % T) + ids[g], at);
            img.set(x, y, deco[g] ? ts.pal.cap[deco[g] - 1] : ts.pal.ramp[ts.stack[layer[g]].mat][fs]);
        }
    return img;
}

void over(Image& dst, const Image& src) {
    for (std::size_t i = 0; i < src.rgba.size(); i += 4) {
        const int sa = src.rgba[i + 3], da = dst.rgba[i + 3];
        if (sa == 0) continue;
        if (sa == 255 || da == 0) {
            std::memcpy(&dst.rgba[i], &src.rgba[i], 4);
            continue;
        }
        // in whole numbers, so that every machine mixes alike
        const int rest = da * (255 - sa), total = sa * 255 + rest;  // the alpha that results, times 255
        for (int k = 0; k < 3; ++k) dst.rgba[i + k] = static_cast<uint8_t>((src.rgba[i + k] * sa * 255 + dst.rgba[i + k] * rest + total / 2) / total);
        dst.rgba[i + 3] = static_cast<uint8_t>((total + 127) / 255);
    }
}

Scene top_scene(uint64_t seed) {
    Scene sc;
    sc.W = 22;
    sc.H = 14;
    sc.s.assign(static_cast<std::size_t>(sc.W + 1) * (sc.H + 1), 3);
    FeatureRng r(seed, salt("top_scene"));
    const double px = 5.0 + r.range(-1.0, 1.0);
    const double py = 9.0 + r.range(-0.8, 0.8);
    const double rx = 3.4 + r.range(-0.4, 0.6);
    const double ry = 2.6 + r.range(-0.3, 0.5);
    const int qx = 12 + r.below(3), qy = 2 + r.below(2);  // square
    const int hx = 14 + r.below(3), hy = 9 + r.below(2);  // floor
    // the path: from the left edge to the square, then down to the floor
    const double path[4][2] = {{-1.0, 2.5 + r.range(-1.0, 1.5)}, {6.0 + r.range(-1.0, 1.0), 3.5 + r.range(-1.0, 1.0)},
                               {qx + 2.0, qy + 2.0}, {hx + 2.0, hy + 1.0}};
    const auto seg_dist = [](double x, double y, const double* a, const double* b) {
        const double vx = b[0] - a[0], vy = b[1] - a[1];
        const double t = std::clamp(((x - a[0]) * vx + (y - a[1]) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
        const double ex = x - a[0] - t * vx, ey = y - a[1] - t * vy;
        return std::sqrt(ex * ex + ey * ey);
    };
    for (int j = 0; j <= sc.H; ++j)
        for (int i = 0; i <= sc.W; ++i) {
            double d = 1e9;
            for (int k = 0; k < 3; ++k) d = std::min(d, seg_dist(i, j, path[k], path[k + 1]));
            if (d < 0.95) sc.at(i, j) = 2;
            const double e = std::sqrt(((i - px) / rx) * ((i - px) / rx) + ((j - py) / ry) * ((j - py) / ry));
            if (e < 1.0) sc.at(i, j) = 0;
            else if (e < 1.0 + 1.25 / rx) sc.at(i, j) = 1;
            if (i >= qx && i <= qx + 5 && j >= qy && j <= qy + 3) sc.at(i, j) = 4;
            if (i >= hx && i <= hx + 4 && j >= hy && j <= hy + 3) sc.at(i, j) = 5;
        }
    return sc;
}

namespace {

// The ground of the terrain stack at a corner of the scene, or at the nearest
// one if (i, j) lies outside it. The stack has deep water below the scene's
// grounds: where a corner has water all around it.
uint8_t terrain_ground(const Scene& sc, int i, int j) {
    const auto scene = [&](int x, int y) { return sc.get(std::clamp(x, 0, sc.W), std::clamp(y, 0, sc.H)); };
    bool deep = true;
    for (int dj = -1; dj <= 1 && deep; ++dj)
        for (int di = -1; di <= 1 && deep; ++di) deep = scene(i + di, j + dj) == 0;
    return static_cast<uint8_t>(deep ? 0 : scene(i, j) + 1);
}

}  // namespace

TileMap top_map(uint64_t seed, const Staging& g) {
    const Scene sc = top_scene(seed);
    TileMap m(sc.W, sc.H, g, seed);
    for (int j = 0; j <= sc.H; ++j)
        for (int i = 0; i <= sc.W; ++i) m.at(i, j) = terrain_ground(sc, i, j);
    fit_codes(m, top_grounds(), g);
    return m;
}

TileMap raised_map(uint64_t seed, const Staging& g, bool raised) {
    const Scene sc = top_scene(seed);
    const int up = 2;  // the rows added at the top: they are grass, like the scene's first row
    TileMap m(sc.W, sc.H + up, g, seed);
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) m.at(i, j) = terrain_ground(sc, i, j - up);
    if (raised) {
        const uint8_t grass = 4, plateau = 7;
        FeatureRng r(seed, salt("raised_map"));
        // along the top: two rows deep, and three in stretches
        int deep_left = 0;
        for (int i = 0; i <= m.W; ++i) {
            const bool dip = r.chance(0.3);
            if (deep_left == 0 && dip) deep_left = 2 + r.below(3);
            const int rows = deep_left > 0 ? 3 : 2;
            if (deep_left > 0) --deep_left;
            for (int j = 0; j < rows; ++j)
                if (m.get(i, j) == grass) m.at(i, j) = plateau;
        }
        // a mound: where the lawn has room for it and a row of grass around it
        const auto lawn = [&](double cx, double cy, double rx, double ry, double more) {
            for (int j = 0; j <= m.H; ++j)
                for (int i = 0; i <= m.W; ++i) {
                    const double e = std::sqrt(((i - cx) / (rx + more)) * ((i - cx) / (rx + more)) + ((j - cy) / (ry + more)) * ((j - cy) / (ry + more)));
                    if (e < 1.0 && m.get(i, j) != grass) return false;
                }
            return true;
        };
        const double rx = 1.7 + r.range(0.0, 0.5);
        const double ry = 1.2 + r.range(0.0, 0.3);
        std::vector<std::pair<double, double>> places;
        for (int j = 2 * (up + 3); j <= 2 * (m.H - 1); ++j)
            for (int i = 4; i <= 2 * (m.W - 2); ++i)
                if (lawn(i / 2.0, j / 2.0, rx, ry, 1.0)) places.push_back({i / 2.0, j / 2.0});
        if (!places.empty()) {
            const auto [cx, cy] = places[static_cast<std::size_t>(r.below(static_cast<int>(places.size())))];
            for (int j = 0; j <= m.H; ++j)
                for (int i = 0; i <= m.W; ++i)
                    if (std::sqrt(((i - cx) / rx) * ((i - cx) / rx) + ((j - cy) / ry) * ((j - cy) / ry)) < 1.0) m.at(i, j) = plateau;
        }
    }
    fit_codes(m, raised ? raised_grounds() : top_grounds(), g);
    return m;
}

namespace {

// How far (x, y) is from the line through the points given, in corners.
double path_distance(double x, double y, const std::vector<std::pair<double, double>>& path) {
    double best = 1e9;
    for (std::size_t k = 0; k + 1 < path.size(); ++k) {
        const double ax = path[k].first, ay = path[k].second;
        const double vx = path[k + 1].first - ax, vy = path[k + 1].second - ay;
        const double t = std::clamp(((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
        const double ex = x - ax - t * vx, ey = y - ay - t * vy;
        best = std::min(best, std::sqrt(ex * ex + ey * ey));
    }
    return best;
}

double in_ellipse(double x, double y, double cx, double cy, double rx, double ry) {
    return std::sqrt(((x - cx) / rx) * ((x - cx) / rx) + ((y - cy) / ry) * ((y - cy) / ry));
}

}  // namespace

TileMap village_map(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kGrass, kCobble, kPlanks, kRug, kRug2, kRoof };
    TileMap m(22, 14, g, seed);
    FeatureRng r(seed, salt("village_map"));
    const int qx = 9 + r.below(2), qy = 6 + r.below(2);  // the square: 5 x 4 corners
    const int fx = 8 + r.below(2), fy = 1;               // the floor: 7 x 4
    const int ax = 1 + r.below(2), ay = 2 + r.below(2);  // huts
    const int bx = 17 + r.below(2), by = 1 + r.below(2);
    const int cx = 15 + r.below(3), cy = 9 + r.below(2);
    const double px = 3.6 + r.range(-0.4, 0.6);          // the pond
    const double py = 10.6 + r.range(-0.3, 0.4);
    const double prx = 2.5 + r.range(-0.2, 0.4);
    const double pry = 1.9 + r.range(-0.2, 0.3);
    // the road: in from the left, through the square, out to the right; a path up to the floor and one to the last hut
    const std::vector<std::pair<double, double>> road = {{-1.0, 6.4 + r.range(-0.6, 0.6)}, {5.0, 6.8 + r.range(-0.5, 0.5)}, {qx + 2.0, qy + 1.5},
                                                         {17.0, 6.6 + r.range(-0.6, 0.6)}, {23.0, 7.2 + r.range(-0.8, 0.8)}};
    const std::vector<std::pair<double, double>> lane = {{qx + 2.0, qy + 1.5}, {fx + 3.0, fy + 3.0}};
    const std::vector<std::pair<double, double>> yard = {{qx + 3.0, qy + 2.5}, {cx + 1.5, cy - 0.5}};
    const auto box = [](int i, int j, int x, int y, int w, int h) { return i >= x && i < x + w && j >= y && j < y + h; };
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            uint8_t t = kGrass;
            if (path_distance(i, j, road) < 0.9 || path_distance(i, j, lane) < 0.6 || path_distance(i, j, yard) < 0.6) t = kDirt;
            if (in_ellipse(i, j, px, py, prx, pry) < 1.0) t = kWater;
            if (box(i, j, qx, qy, 5, 4)) t = kCobble;
            if (box(i, j, fx, fy, 7, 4)) t = kPlanks;
            if (box(i, j, fx + 1, fy + 1, 3, 2)) t = kRug;
            if (box(i, j, fx + 5, fy + 1, 1, 2)) t = kRug2;
            if (box(i, j, ax, ay, 4, 3) || box(i, j, bx, by, 4, 3) || box(i, j, cx, cy, 3, 3)) t = kRoof;
            m.at(i, j) = t;
        }
    fit_codes(m, village_grounds(), g);
    return m;
}

TileMap badlands_map(uint64_t seed, const Staging& g) {
    enum : uint8_t { kLava, kDirt, kCracked, kCobble, kMesa };
    TileMap m(22, 14, g, seed);
    FeatureRng r(seed, salt("badlands_map"));
    const double lx = 7.0 + r.range(-1.0, 1.0);  // the lake
    const double ly = 8.2 + r.range(-0.5, 0.5);
    const double lrx = 3.3 + r.range(-0.3, 0.5);
    const double lry = 2.3 + r.range(-0.2, 0.4);
    // the stream: down from the mesa on the right into the lake
    const std::vector<std::pair<double, double>> stream = {{18.0 + r.range(-1.0, 1.0), 2.0}, {15.5 + r.range(-0.8, 0.8), 5.5 + r.range(-0.5, 0.5)},
                                                           {12.0 + r.range(-0.5, 0.5), 7.0 + r.range(-0.5, 0.5)}, {lx, ly}};
    // a basin that has dried out
    const double bx = 16.5 + r.range(-1.0, 1.0), by = 10.8 + r.range(-0.5, 0.5);
    const int road_x = 1 + r.below(2), road_y = 4 + r.below(2);  // what is left of a road: 6 x 2 corners, with a gap
    const int gap = 2 + r.below(3);
    const int butte_x = 1 + r.below(3), butte_y = 10 + r.below(2);
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            uint8_t t = kDirt;
            // the ground has cracked in the heat around the lava
            if (in_ellipse(i, j, lx, ly, lrx + 2.4, lry + 2.0) < 1.0 || path_distance(i, j, stream) < 2.1 || in_ellipse(i, j, bx, by, 3.2, 1.9) < 1.0) t = kCracked;
            if (i >= road_x && i < road_x + 6 && j >= road_y && j < road_y + 2 && i != road_x + gap) t = kCobble;
            if (path_distance(i, j, stream) < 0.75 || in_ellipse(i, j, lx, ly, lrx, lry) < 1.0) t = kLava;
            m.at(i, j) = t;
        }
    // the mesa along the top: two rows deep, and three in stretches; the stream comes out of it
    int deep_left = 0;
    for (int i = 0; i <= m.W; ++i) {
        const bool dip = r.chance(0.3);
        if (deep_left == 0 && dip) deep_left = 2 + r.below(3);
        const int rows = deep_left > 0 ? 3 : 2;
        if (deep_left > 0) --deep_left;
        for (int j = 0; j < rows; ++j)
            if (m.get(i, j) != kLava) m.at(i, j) = kMesa;
    }
    for (int j = butte_y; j < butte_y + 3; ++j)
        for (int i = butte_x; i < butte_x + 3; ++i)
            if (m.get(i, j) == kDirt && !((i == butte_x || i == butte_x + 2) && j == butte_y + 2)) m.at(i, j) = kMesa;
    fit_codes(m, badlands_grounds(), g);
    return m;
}

TileMap woods_map(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kForest, kGrass, kCobble, kHedge };
    TileMap m(22, 14, g, seed);
    FeatureRng r(seed, salt("woods_map"));
    // the forest: over the upper left, down the right side, and a wood of its own at the lower left
    const double ax = 6.0 + r.range(-0.8, 0.8), ay = 2.4 + r.range(-0.4, 0.4);
    const double arx = 8.4 + r.range(-0.5, 0.5), ary = 4.8 + r.range(-0.4, 0.4);
    const double bx = 20.2 + r.range(-0.5, 0.5), by = 7.5 + r.range(-1.0, 1.0);
    const double brx = 4.4 + r.range(-0.4, 0.4), bry = 6.6 + r.range(-0.5, 0.5);
    const double cx = 2.2 + r.range(-0.5, 0.5), cy = 13.2 + r.range(-0.4, 0.4);
    const double crx = 3.6 + r.range(-0.3, 0.3), cry = 2.7 + r.range(-0.3, 0.3);
    // the pond, in the glade
    const double px = 12.4 + r.range(-0.6, 0.6), py = 9.6 + r.range(-0.4, 0.4);
    const double prx = 2.6 + r.range(-0.2, 0.4), pry = 1.8 + r.range(-0.2, 0.3);
    // the path: in at the bottom, up through the glade, on under the trees and out at the top
    const double x0 = 7.6 + r.range(-0.6, 0.6);
    const double x1 = 8.2 + r.range(-0.5, 0.5), y1 = 9.6 + r.range(-0.5, 0.5);
    const double x2 = 11.0 + r.range(-0.6, 0.6), y2 = 5.4 + r.range(-0.5, 0.5);
    const double x3 = 14.6 + r.range(-0.6, 0.6);
    const std::vector<std::pair<double, double>> path = {{x0, 15.5}, {x1, y1}, {x2, y2}, {x3, 1.6}, {x3 + 1.2, -1.5}};
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            uint8_t t = kGrass;
            if (in_ellipse(i, j, ax, ay, arx, ary) < 1.0 || in_ellipse(i, j, bx, by, brx, bry) < 1.0 || in_ellipse(i, j, cx, cy, crx, cry) < 1.0) t = kForest;
            if (path_distance(i, j, path) < 0.72) t = kDirt;
            if (in_ellipse(i, j, px, py, prx, pry) < 1.0) t = kWater;
            m.at(i, j) = t;
        }
    fit_codes(m, woods_grounds(), g);
    return m;
}

TileMap maze_map(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kForest, kGrass, kCobble, kHedge };
    TileMap m(22, 14, g, seed);
    FeatureRng r(seed, salt("maze_map"));
    // The plot: one cell of the automaton to a corner of the map.
    const int w = 19, h = 11, left = 2, top = 1;
    Grid wall = life_like(random_grid(w, h, 0.45, r.fork(1)), life_rule("B3/S1234"), 60, false);
    const auto at = [&](int x, int y) -> uint8_t& { return wall.v[static_cast<std::size_t>(y) * w + x]; };
    // a hedge all around it; the court in the middle, and a ring of walk around the court
    const int mx = w / 2, my = h / 2;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1) at(x, y) = 1;
            if (std::abs(x - mx) <= 1 && std::abs(y - my) <= 1) at(x, y) = 0;
        }
    // the gate: in the south side, where a walk runs behind the hedge; the one of them nearest the middle
    int gate = -1;
    for (int x = 1; x < w - 1; ++x)
        if (!at(x, h - 2) && (gate < 0 || std::abs(x - mx) < std::abs(gate - mx))) gate = x;
    if (gate < 0) {
        gate = mx;
        at(gate, h - 2) = 0;
    }
    at(gate, h - 1) = 0;
    // A way from the gate to the court: the one that cuts through the fewest
    // hedges (walks cost nothing, a cell of hedge one cut; the hedge around
    // the plot stays).
    {
        const int n = w * h, from = (h - 1) * w + gate, to = my * w + mx;
        std::vector<int> cost(static_cast<std::size_t>(n), 1 << 20), came(static_cast<std::size_t>(n), -1);
        std::deque<int> open;
        cost[static_cast<std::size_t>(from)] = 0;
        open.push_back(from);
        while (!open.empty()) {
            const int c = open.front();
            open.pop_front();
            const int x = c % w, y = c / w;
            static const int kStep[4][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
            for (const auto& s : kStep) {
                const int nx = x + s[0], ny = y + s[1];
                if (nx < 1 || ny < 1 || nx >= w - 1 || ny >= h - 1) continue;
                const int d = ny * w + nx, step = at(nx, ny) ? 1 : 0;
                if (cost[static_cast<std::size_t>(c)] + step >= cost[static_cast<std::size_t>(d)]) continue;
                cost[static_cast<std::size_t>(d)] = cost[static_cast<std::size_t>(c)] + step;
                came[static_cast<std::size_t>(d)] = c;
                if (step) open.push_back(d);
                else open.push_front(d);
            }
        }
        for (int c = to; c >= 0 && c != from; c = came[static_cast<std::size_t>(c)]) wall.v[static_cast<std::size_t>(c)] = 0;
    }
    // No walk is shut in: one that cannot be reached is joined to those that
    // lead to the gate, the nearest first, again by the way that cuts through
    // the fewest hedges.
    for (;;) {
        const int n = w * h, from = (h - 1) * w + gate;
        static const int kStep[4][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
        std::vector<int> cost(static_cast<std::size_t>(n), 1 << 20), came(static_cast<std::size_t>(n), -1);
        std::deque<int> open;
        cost[static_cast<std::size_t>(from)] = 0;
        open.push_back(from);
        int found = -1;
        while (!open.empty() && found < 0) {
            const int c = open.front();
            open.pop_front();
            if (cost[static_cast<std::size_t>(c)] > 0 && !wall.v[static_cast<std::size_t>(c)]) {
                found = c;  // a walk beyond a hedge
                break;
            }
            const int x = c % w, y = c / w;
            for (const auto& s : kStep) {
                const int nx = x + s[0], ny = y + s[1];
                if (nx < 1 || ny < 1 || nx >= w - 1 || ny >= h - 1) continue;
                const int d = ny * w + nx, step = at(nx, ny) ? 1 : 0;
                if (cost[static_cast<std::size_t>(c)] + step >= cost[static_cast<std::size_t>(d)]) continue;
                cost[static_cast<std::size_t>(d)] = cost[static_cast<std::size_t>(c)] + step;
                came[static_cast<std::size_t>(d)] = c;
                if (step) open.push_back(d);
                else open.push_front(d);
            }
        }
        if (found < 0) break;
        for (int c = found; c >= 0 && c != from; c = came[static_cast<std::size_t>(c)]) wall.v[static_cast<std::size_t>(c)] = 0;
    }
    const double lean = r.range(-1.5, 1.5);
    const std::vector<std::pair<double, double>> path = {{left + gate, top + h - 1.0}, {left + gate + lean * 0.3, top + h + 1.0}, {left + gate + lean, 15.5}};
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            uint8_t t = kGrass;
            if (path_distance(i, j, path) < 0.6) t = kDirt;
            const int x = i - left, y = j - top;
            if (x >= 0 && y >= 0 && x < w && y < h) {
                t = at(x, y) ? kHedge : kDirt;
                if (std::abs(x - mx) <= 1 && std::abs(y - my) <= 1) t = x == mx && y == my ? kWater : kCobble;
            }
            m.at(i, j) = t;
        }
    fit_codes(m, woods_grounds(), g);
    return m;
}

namespace {

// The town: its ground and its houses, laid out together.
struct TownPlan {
    TileMap ground;
    std::vector<Building> houses;
};

TownPlan town_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kGrass, kCobble, kMosaic, kGlazed };
    TownPlan t{TileMap(32, 25, g, seed), {}};
    TileMap& m = t.ground;
    FeatureRng r(seed, salt("town_plan"));
    const auto box = [&](int x0, int y0, int x1, int y1, uint8_t v) {
        for (int j = std::max(0, y0); j <= std::min(m.H, y1); ++j)
            for (int i = std::max(0, x0); i <= std::min(m.W, x1); ++i) m.at(i, j) = v;
    };
    // Grass, and a canal along the east side.
    box(0, 0, m.W, m.H, kGrass);
    box(29, 0, m.W, m.H, kWater);
    // Three rows of houses, each with a street of cobbles before it: the
    // houses' fronts stand on its north side. The middle street is the main
    // one, a tile wider. All three cross the canal, and a street from north
    // to south crosses them all.
    const int feet[3] = {7, 16, 24};
    box(0, feet[0], m.W, feet[0] + 1, kCobble);
    box(0, feet[1], m.W, feet[1] + 2, kCobble);
    box(0, feet[2], m.W, feet[2] + 1, kCobble);
    box(15, 0, 16, m.H, kCobble);
    // A square of mosaic on the lowest row, where the street from the north
    // comes down to it, and in it a court of glazed tiles.
    box(11, feet[2] - 5, 20, feet[2], kMosaic);
    box(13, feet[2] - 4, 18, feet[2] - 2, kGlazed);
    // The houses: along each row from west to east, of four to six tiles,
    // with gardens of up to two tiles between them; none on the streets, the
    // square or the canal.
    for (int row = 0; row < 3; ++row) {
        const int foot = feet[row];
        const int spans[2][2] = {{1, 14}, {17, 28}};
        for (const auto& span : spans) {
            const int from = span[0], to = row == 2 ? (span[0] == 1 ? 10 : 28) : span[1];
            const int start = row == 2 && span[0] == 17 ? 21 : from;
            int x = start + r.below(2);
            while (x + 4 <= to) {
                const int w = std::min(4 + r.below(3), to - x);
                const int h = row == 2 ? 5 : 5 + r.below(2);
                Building b;
                b.x = x;
                b.y = foot - h;
                b.w = w;
                b.h = h;
                t.houses.push_back(b);
                const int garden = r.below(2);
                const int wider = r.chance(0.25) ? 1 : 0;
                x += w + garden + wider;
            }
        }
    }
    fit_codes(m, town_grounds(), g);
    return t;
}

}  // namespace

TileMap town_map(uint64_t seed, const Staging& g) { return town_plan(seed, g).ground; }

std::vector<Building> town_buildings(uint64_t seed, const Staging& g) { return town_plan(seed, g).houses; }

TileMap winter_map(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kIce, kDirt, kGrass, kSnow, kCobble };
    TileMap m(18, 12, g, seed);
    FeatureRng r(seed, salt("winter_map"));
    const double px = 5.5 + r.range(-0.6, 0.6), py = 7.4 + r.range(-0.5, 0.5);  // the pond
    const double prx = 4.2 + r.range(-0.3, 0.3), pry = 3.3 + r.range(-0.3, 0.3);
    const double ox = px - 0.5 + r.range(-0.6, 0.6), oy = py + r.range(-0.4, 0.4);  // the water that is still open
    const double gx = 14.2 + r.range(-0.6, 0.6), gy = 2.0 + r.range(-0.4, 0.4);  // the grass that shows
    const double lane = 14.8 + r.range(-0.6, 0.6);
    const std::vector<std::pair<double, double>> path = {{lane, -1.0}, {lane + r.range(-0.8, 0.8), 6.0}, {lane + r.range(-1.0, 1.0), 13.0}};
    const int px0 = static_cast<int>(lane) - 1 + r.below(2), py0 = 8 + r.below(2);  // the paving
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            uint8_t t = kSnow;
            if (in_ellipse(i, j, gx, gy, 3.2, 2.2) < 1.0) t = kGrass;
            if (in_ellipse(i, j, px, py, prx, pry) < 1.0) t = kIce;
            if (in_ellipse(i, j, ox, oy, 1.6, 1.2) < 1.0) t = kWater;
            if (path_distance(i, j, path) < 0.6) t = kDirt;
            if (i >= px0 && i <= px0 + 2 && j >= py0 && j <= py0 + 1) t = kCobble;
            m.at(i, j) = t;
        }
    fit_codes(m, winter_grounds(), g);
    return m;
}

namespace {

struct Plan {
    TileMap ground;
    std::vector<Building> buildings;
};

// A row of buildings of a kind with their fronts on row `foot`, from column
// `from` to `to` (exclusive), w and h of each drawn from the ranges given,
// with a gap of up to `gap` tiles between them; none on the columns in skip.
void row_of(std::vector<Building>& out, FeatureRng& r, const char* kind, int foot, int from, int to, int w0, int w1, int h0, int h1, int gap,
            std::pair<int, int> skip = {-1, -1}) {
    int x = from + r.below(2);
    while (x + w0 <= to) {
        int w = std::min(w0 + r.below(w1 - w0 + 1), to - x);
        if (skip.first >= 0 && x < skip.second && x + w > skip.first) {
            if (x + w0 <= skip.first) w = skip.first - x;
            else {
                x = skip.second;
                continue;
            }
        }
        const int h = h0 + r.below(h1 - h0 + 1);
        Building b;
        b.kind = kind;
        b.x = x;
        b.y = foot - h;
        b.w = w;
        b.h = h;
        out.push_back(b);
        const int gap_now = r.below(gap + 1);
        x += w + gap_now;
    }
}

Plan works_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kConcrete, kTread, kGrating, kIron };
    Plan t{TileMap(30, 20, g, seed), {}};
    TileMap& m = t.ground;
    FeatureRng r(seed, salt("works_plan"));
    const auto box = [&](int x0, int y0, int x1, int y1, uint8_t v) {
        for (int j = std::max(0, y0); j <= std::min(m.H, y1); ++j)
            for (int i = std::max(0, x0); i <= std::min(m.W, x1); ++i) m.at(i, j) = v;
    };
    // a yard of concrete; halls along its top, their fronts on an apron of
    // tread plate; a canal along the bottom with a quay of riveted iron, and
    // a walk of tread plate down the yard and over the canal
    box(0, 0, m.W, m.H, kConcrete);
    const int canal = 16 + r.below(2);
    box(0, canal - 1, m.W, canal - 1, kIron);
    box(0, canal, m.W, canal + 1, kWater);
    box(0, canal + 2, m.W, m.H, kDirt);
    box(0, 9, m.W, 10, kTread);
    const int bridge = 12 + r.below(4);
    box(bridge, 9, bridge + 1, m.H, kTread);
    // a pit under a grating, clear of the walk
    const int pit = bridge > 15 ? 4 + r.below(4) : 20 + r.below(4);
    box(pit - 1, 11, pit + 4, 14, kTread);
    box(pit, 12, pit + 3, 13, kGrating);
    row_of(t.buildings, r, "hall", 9, 1, m.W - 1, 6, 9, 6, 8, 2);
    fit_codes(m, works_grounds(), g);
    return t;
}

Plan station_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kGrating, kHull, kDeck, kTread };
    Plan t{TileMap(28, 18, g, seed), {}};
    TileMap& m = t.ground;
    FeatureRng r(seed, salt("station_plan"));
    const auto box = [&](int x0, int y0, int x1, int y1, uint8_t v) {
        for (int j = std::max(0, y0); j <= std::min(m.H, y1); ++j)
            for (int i = std::max(0, x0); i <= std::min(m.W, x1); ++i) m.at(i, j) = v;
    };
    // plating; two rows of modules with their fronts on decks with lights in
    // them, and a deck from north to south across both; a pit under a
    // grating with a walk of tread plate round it, among the lower row
    box(0, 0, m.W, m.H, kHull);
    box(0, 8, m.W, 9, kDeck);
    box(0, 16, m.W, 17, kDeck);
    const int col = 12 + r.below(3);
    box(col, 0, col + 1, m.H, kDeck);
    const int pit = col > 13 ? 3 + r.below(3) : 18 + r.below(3);
    box(pit - 1, 10, pit + 4, 14, kTread);
    box(pit, 11, pit + 3, 13, kGrating);
    row_of(t.buildings, r, "module", 8, 1, m.W - 1, 4, 7, 4, 6, 1, {col, col + 2});
    row_of(t.buildings, r, "module", 16, 1, m.W - 1, 3, 6, 4, 5, 1, {std::min(col, pit - 1), std::max(col + 2, pit + 5)});
    // (the lower row keeps clear of the deck and of the pit: they lie side by side)
    t.buildings.erase(std::remove_if(t.buildings.begin(), t.buildings.end(),
                                     [&](const Building& b) {
                                         return b.y >= 9 && ((b.x < col + 2 && b.x + b.w > col) || (b.x < pit + 5 && b.x + b.w > pit - 1));
                                     }),
                      t.buildings.end());
    fit_codes(m, station_grounds(), g);
    return t;
}

Plan walled_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kGrass, kCobble, kMosaic, kGlazed };
    Plan t{TileMap(34, 28, g, seed), {}};
    TileMap& m = t.ground;
    FeatureRng r(seed, salt("walled_plan"));
    const auto box = [&](int x0, int y0, int x1, int y1, uint8_t v) {
        for (int j = std::max(0, y0); j <= std::min(m.H, y1); ++j)
            for (int i = std::max(0, x0); i <= std::min(m.W, x1); ++i) m.at(i, j) = v;
    };
    // A rampart round a court, a moat round the rampart, a causeway over the
    // moat to the gate and a road away from it; in the court a street with a
    // row of houses on it, and a square of mosaic before the gate.
    box(0, 0, m.W, m.H, kGrass);
    box(1, 0, 33, 27, kWater);
    box(3, 2, 31, 25, kGrass);
    Building wall;
    wall.kind = "rampart";
    wall.x = 3, wall.y = 2, wall.w = 28, wall.h = 23;
    t.buildings.push_back(wall);
    const int gate = 3 + 28 / 2;  // the corner below the middle of the gate
    box(gate - 1, 15, gate, m.H, kCobble);  // the road, through the gate and over the moat
    box(5, 15, 29, 16, kCobble);            // the street
    box(gate - 5, 17, gate + 4, 19, kMosaic);
    box(gate - 3, 18, gate + 2, 18, kGlazed);
    box(gate - 1, 17, gate, m.H, kCobble);
    std::vector<Building> houses;
    row_of(houses, r, "house", 15, 5, 29, 4, 6, 4, 6, 1);
    for (Building& b : houses) b.y = std::max(b.y, 15 - 6);
    t.buildings.insert(t.buildings.end(), houses.begin(), houses.end());
    fit_codes(m, town_grounds(), g);
    return t;
}

}  // namespace

TileMap works_map(uint64_t seed, const Staging& g) { return works_plan(seed, g).ground; }
std::vector<Building> works_buildings(uint64_t seed, const Staging& g) { return works_plan(seed, g).buildings; }
TileMap station_map(uint64_t seed, const Staging& g) { return station_plan(seed, g).ground; }
std::vector<Building> station_buildings(uint64_t seed, const Staging& g) { return station_plan(seed, g).buildings; }
TileMap walled_map(uint64_t seed, const Staging& g) { return walled_plan(seed, g).ground; }
std::vector<Building> walled_buildings(uint64_t seed, const Staging& g) { return walled_plan(seed, g).buildings; }

std::vector<LayerDef> top_stack() {
    std::vector<LayerDef> st(6);
    st[0].mat = kWater;
    st[0].foam = true;
    st[1].mat = kSand;
    st[1].edge_amp = 0.16;
    st[1].rim_dark = 2;
    st[1].shadow = false;
    st[2].mat = kDirt;
    st[2].rim_dark = 1;
    st[2].rim_lit = 2;
    st[2].edge_amp = 0.28;
    st[3].mat = kGrass;
    st[3].rim_dark = 1;
    st[3].rim_lit = 2;
    st[3].edge_amp = 0.34;
    st[3].edge_cell = 3;
    st[4].mat = kCobble;
    st[4].organic = false;
    st[4].rim_dark = 0;
    st[4].rim_lit = 1;
    st[4].trim = true;
    st[5].mat = kPlanks;
    st[5].organic = false;
    st[5].rim_dark = 0;
    st[5].rim_lit = 1;
    st[5].trim = true;
    return st;
}

SideScene side_scene(uint64_t seed) {
    SideScene sc;
    for (Scene* q : {&sc.main, &sc.bg, &sc.plat}) {
        q->W = 22;
        q->H = 14;
        q->s.assign(static_cast<std::size_t>(q->W + 1) * (q->H + 1), 0);
    }
    const int W = sc.main.W, H = sc.main.H;
    FeatureRng r(seed, salt("side_scene"));
    std::vector<int> h(W + 1);
    int y = 8 + r.below(2);
    for (int i = 0; i <= W; ++i) {
        h[i] = y;
        if (i % 2 == 1) {
            const int step = r.below(3) - 1;
            y = std::clamp(y + step, 7, 9);
        }
    }
    const int chasm = 8 + r.below(2);
    const int bx = 16 + r.below(2);  // ruin
    for (int i = bx - 1; i <= std::min(W, bx + 4); ++i) h[i] = h[bx];  // level ground under the ruin
    const int ox = 2 + r.below(3);   // rock outcrop
    const int ix = 10 + r.below(2), iy = 3 + r.below(2);  // floating island
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            int v = 0;
            if (j >= h[i]) v = 1;
            if (j >= h[i] + 3) v = 2;
            const int rock_top = 13 + ((i * 7 + static_cast<int>(seed)) % 4 == 0 ? -1 : 0);
            if (j >= rock_top) v = 3;
            // a boulder half buried in the ground
            if ((i == ox || i == ox + 1) && j >= h[i] - 1 && j <= h[i] + 1) v = 3;
            if (i >= chasm && i <= chasm + 1) v = j >= 13 ? 3 : 0;
            if (i >= ix && i <= ix + 3 && j >= iy && j <= iy + 1) v = (j == iy + 1 && i > ix && i < ix + 3) ? 3 : 1;
            // the ruin: two piers and a lintel, one pier broken off lower
            const int top = h[bx] - 5;
            if (i >= bx && i <= bx + 3 && j >= top && j < h[bx]) {
                const bool door = (i == bx + 1 || i == bx + 2) && j >= top + 2;
                const bool broken = i == bx + 3 && j == top;
                if (!door && !broken) v = 4;
                sc.bg.at(i, j) = 1;
            }
            sc.main.at(i, j) = static_cast<uint8_t>(v);
        }
    // platforms: from the left hill toward the island, and beside the ruin
    for (int i = 5; i <= 7; ++i) sc.plat.at(i, h[5] - 3) = 1;
    for (int i = bx - 4; i <= bx - 2; ++i) sc.plat.at(i, h[bx] - 3) = 1;
    return sc;
}

SideMaps side_maps(uint64_t seed, const Staging& g) {
    const SideScene sc = side_scene(seed);
    const auto map = [&](const Scene& scene, const std::vector<Ground>& stack) {
        TileMap m(scene.W, scene.H, g, seed);
        m.ground = scene.s;
        fit_codes(m, stack, g);
        return m;
    };
    return {map(sc.bg, wall_grounds()), map(sc.main, side_grounds()), map(sc.plat, platform_grounds())};
}

SideMaps cave_maps(uint64_t seed, const Staging& g) {
    enum : uint8_t { kAir, kSoil, kDeep, kRock };
    const int W = 22, H = 14;
    FeatureRng r(seed, salt("cave_map"));
    // the hill: level over pairs of corners, a step up or down between them
    std::vector<int> top(static_cast<std::size_t>(W) + 1);
    int y = 3 + r.below(2);
    for (int i = 0; i <= W; ++i) {
        top[static_cast<std::size_t>(i)] = y;
        if (i % 2 == 1) {
            const int step = r.below(3) - 1;
            y = std::clamp(y + step, 3, 4);
        }
    }
    const int shaft = 4 + r.below(3);  // two corners wide
    // the cavern: where its roof ends and where its floor begins
    std::vector<int> roof(static_cast<std::size_t>(W) + 1), floor(static_cast<std::size_t>(W) + 1);
    int ry = 9, fy = 12;
    for (int i = 0; i <= W; ++i) {
        roof[static_cast<std::size_t>(i)] = ry;
        floor[static_cast<std::size_t>(i)] = fy;
        if (i % 2 == 0) {
            const int step = r.below(3) - 1;
            ry = std::clamp(ry + step, 8, 9);
        }
        if (i % 3 == 2) {
            const int step = r.below(3) - 1;
            fy = std::clamp(fy + step, 11, 12);
        }
    }
    const int dome = 10 + r.below(3);    // where the roof is highest
    const int pillar = 14 + r.below(2);  // where the roof hangs down to a corner above the floor
    const int ledge = 17 + r.below(2);   // a step up in the floor, to the end of the cavern
    SideMaps maps;
    for (TileMap* m : {&maps.wall, &maps.terrain, &maps.platform}) *m = TileMap(W, H, g, seed);
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const std::size_t at = static_cast<std::size_t>(i);
            int v = kAir;
            if (j >= top[at]) v = kSoil;
            if (j >= top[at] + 2) v = kDeep;
            const bool near_shaft = i >= shaft - 2 && i <= shaft + 3;
            const int rock_top = (near_shaft ? 9 : 7) - ((i * 5 + static_cast<int>(seed % 7)) % 4 == 0 ? 1 : 0);
            if (j >= rock_top) v = kRock;
            if (i >= 2 && i <= 20) {
                const int pinch = i == 2 || i == 20 ? 1 : 0;  // its ends are rounded
                const auto low_of = [&](int k) { return floor[static_cast<std::size_t>(k)] - (k == 2 || k == 20 ? 1 : 0) - (k >= ledge ? 1 : 0); };
                const int low = low_of(i);
                // (under the curtain the way is a corner high, above the higher of the floors on its two sides)
                const int high = i == pillar ? std::min({low_of(i - 1), low, low_of(i + 1)}) - 1 : roof[at] + pinch - (i >= dome && i <= dome + 1 ? 1 : 0);
                if (j >= high && j < low) v = kAir;
            }
            if ((i == shaft || i == shaft + 1) && j < floor[at]) v = kAir;
            maps.terrain.at(i, j) = static_cast<uint8_t>(v);
        }
    // Behind the cavern and the shaft, the rock at the back of the cave: where
    // they are open, and a corner further into the ground all around, so that
    // its border lies behind the terrain. The shaft has it from two corners
    // below its lower rim, and nothing has it above that: its upper border
    // runs level there, across the shaft and behind the ground beside it.
    {
        const int mouth = std::max(top[static_cast<std::size_t>(shaft) - 1], top[static_cast<std::size_t>(shaft) + 2]) + 2;
        const auto inside = [&](int i, int j) {
            if (i < 0 || j < 0 || i > W || j > H || maps.terrain.at(i, j) != kAir) return false;
            return j >= 7 || ((i == shaft || i == shaft + 1) && j >= mouth);
        };
        for (int j = 0; j <= H; ++j)
            for (int i = 0; i <= W; ++i) {
                bool behind = inside(i, j);
                if (!behind && maps.terrain.at(i, j) != kAir)
                    for (int dj = -1; dj <= 1 && !behind; ++dj)
                        for (int di = -1; di <= 1 && !behind; ++di) behind = inside(i + di, j + dj);
                if (behind && j >= mouth) maps.wall.at(i, j) = 2;
            }
    }
    // a platform: a landing where the shaft opens into the cavern
    for (int i = shaft - 1; i <= shaft; ++i) maps.platform.at(i, 10) = 1;
    fit_codes(maps.wall, wall_grounds(), g);
    fit_codes(maps.terrain, side_grounds(), g);
    fit_codes(maps.platform, platform_grounds(), g);
    return maps;
}

std::vector<LayerDef> side_stack() {
    std::vector<LayerDef> st(5);
    st[0].mat = kAir;
    st[1].mat = kSoil;
    st[1].cap = true;
    st[1].rim_dark = 1;
    st[1].rim_lit = 4;
    st[1].edge_amp = 0.26;
    st[2].mat = kDeep;
    st[2].rim_dark = 1;
    st[2].rim_lit = 3;
    st[2].edge_amp = 0.30;
    st[3].mat = kRock;
    st[3].rim_dark = 1;
    st[3].rim_lit = 4;
    st[3].rim_soft = 1;
    st[3].edge_amp = 0.30;
    st[4].mat = kBrick;
    st[4].organic = false;
    st[4].rim_dark = 1;
    st[4].rim_lit = 4;
    st[4].rim_soft = 1;
    return st;
}

std::vector<LayerDef> plat_stack() {
    std::vector<LayerDef> st(2);
    st[0].mat = kAir;
    st[1].mat = kWood;
    st[1].organic = false;
    st[1].thin = 3;
    st[1].rim_dark = 1;
    st[1].rim_lit = 4;
    return st;
}

std::vector<LayerDef> bg_stack() {
    std::vector<LayerDef> st(2);
    st[0].mat = kAir;
    st[1].mat = kBgWall;
    st[1].organic = false;
    st[1].rim_dark = 1;
    st[1].rim_lit = 2;
    st[1].rim_under = 1;
    return st;
}

}  // namespace spritegen::tiles
