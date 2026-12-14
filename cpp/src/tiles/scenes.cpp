#include "spritegen/tiles/scenes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <tuple>
#include <utility>
#include <vector>

#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/objects.hpp"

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

// The tiles of a line of a sample map, as they are laid out: straight
// stretches and rings, then kept to the ground the line belongs on, and
// tidied: a tile left alone is no line.
struct LinePaint {
    MapLines line;
    int W, H;
    LinePaint(const char* kind, int design, int W_, int H_) : W(W_), H(H_) {
        line.kind = kind;
        line.design = design;
        line.on.assign(static_cast<std::size_t>(W) * H, 0);
    }
    bool at(int i, int j) const { return i >= 0 && j >= 0 && i < W && j < H && line.on[static_cast<std::size_t>(j) * W + i]; }
    void set(int i, int j, bool v = true) {
        if (i >= 0 && j >= 0 && i < W && j < H) line.on[static_cast<std::size_t>(j) * W + i] = v ? 1 : 0;
    }
    // a straight stretch from one tile to another, along a row or a column
    void run(int x0, int y0, int x1, int y1) {
        if (y0 == y1)
            for (int i = std::min(x0, x1); i <= std::max(x0, x1); ++i) set(i, y0);
        else
            for (int j = std::min(y0, y1); j <= std::max(y0, y1); ++j) set(x0, j);
    }
    // the tiles round the edge of a rectangle of tiles
    void ring(int x0, int y0, int x1, int y1) {
        run(x0, y0, x1, y0);
        run(x0, y1, x1, y1);
        run(x0, y0, x0, y1);
        run(x1, y0, x1, y1);
    }
    // keeps the tiles where `keep` says so (a tile is kept if its four corners are of the ground the line belongs on)
    template <class Keep>
    void keep_if(Keep keep) {
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i)
                if (at(i, j) && !keep(i, j)) set(i, j, false);
    }
    // takes away the tiles that have no neighbour on the line
    void tidy() {
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i)
                if (at(i, j) && !at(i - 1, j) && !at(i + 1, j) && !at(i, j - 1) && !at(i, j + 1)) set(i, j, false);
    }
};

// Are all four corners of tile (i, j) on one of the grounds of `mask` (bit g for ground g)?
bool corners_on(const TileMap& m, int i, int j, unsigned mask) {
    if (i < 0 || j < 0 || i >= m.W || j >= m.H) return false;
    for (int dj = 0; dj <= 1; ++dj)
        for (int di = 0; di <= 1; ++di)
            if (!((mask >> m.get(i + di, j + dj)) & 1u)) return false;
    return true;
}

}  // namespace

namespace {

struct VillagePlan {
    TileMap ground;
    std::vector<MapLines> lines;
};

VillagePlan village_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kGrass, kCobble, kPlanks, kRug, kRug2, kRoof };
    VillagePlan v{TileMap(28, 17, g, seed), {}};
    TileMap& m = v.ground;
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
                                                         {17.0, 6.6 + r.range(-0.6, 0.6)}, {29.0, 7.2 + r.range(-0.8, 0.8)}};
    const std::vector<std::pair<double, double>> lane = {{qx + 2.0, qy + 1.5}, {fx + 3.0, fy + 3.0}};
    const std::vector<std::pair<double, double>> yard = {{qx + 3.0, qy + 2.5}, {cx + 1.5, cy - 0.5}};
    // east of the road's bend a field of bare earth in a fence; north of the road a garden in pickets
    const int ex = 20 + r.below(2), ey = 10 + r.below(2);  // the field: 6 x 5 corners
    const int gx = 23 + r.below(2);                         // the garden: 3 or 4 x 3 tiles inside its fence
    const int gate = ex + 1 + r.below(3);                   // the field's gate, and a track to it from the road
    const std::vector<std::pair<double, double>> track = {{gate + 0.5, ey - 0.5}, {gate + 0.5 + r.range(-0.5, 0.5), 7.0}};
    const auto box = [](int i, int j, int x, int y, int w, int h) { return i >= x && i < x + w && j >= y && j < y + h; };
    const auto on_road = [&](double i, double j) { return path_distance(i, j, road) < 0.9 || path_distance(i, j, lane) < 0.6 || path_distance(i, j, yard) < 0.6; };
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            uint8_t t = kGrass;
            if (box(i, j, ex, ey, 6, 5) || path_distance(i, j, track) < 0.55) t = kDirt;
            if (box(i, j, 8, 12, cx - 9, 3)) t = kDirt;  // the floor of the pen, trodden bare
            if (on_road(i, j)) t = kDirt;
            if (in_ellipse(i, j, px, py, prx, pry) < 1.0) t = kWater;
            if (box(i, j, qx, qy, 5, 4)) t = kCobble;
            if (box(i, j, fx, fy, 7, 4)) t = kPlanks;
            if (box(i, j, fx + 1, fy + 1, 3, 2)) t = kRug;
            if (box(i, j, fx + 5, fy + 1, 1, 2)) t = kRug2;
            if (box(i, j, ax, ay, 4, 3) || box(i, j, bx, by, 4, 3) || box(i, j, cx, cy, 3, 3)) t = kRoof;
            m.at(i, j) = t;
        }
    fit_codes(m, village_grounds(), g);
    // A line keeps to grass (and the edge of the field), clear of the road and its paths.
    const auto clear = [&](int i, int j) {
        if (!corners_on(m, i, j, (1u << kGrass) | (1u << kDirt))) return false;
        for (int dj = 0; dj <= 1; ++dj)
            for (int di = 0; di <= 1; ++di)
                if (on_road(i + di, j + dj)) return false;
        return true;
    };
    // the field: a fence of rails round it, with a gate toward the road
    LinePaint fence("fence", 0, m.W, m.H);
    fence.ring(ex - 1, ey - 1, ex + 5, ey + 4);
    fence.set(gate, ey - 1, false);
    fence.keep_if(clear);
    fence.tidy();
    // the garden: white pickets, the gate on the side of the road
    LinePaint pickets("fence", 1, m.W, m.H);
    pickets.ring(gx - 1, 0, std::min(gx + 4, m.W - 1), 4);
    pickets.set(gx + 1 + r.below(2), 4, false);
    pickets.keep_if(clear);
    pickets.tidy();
    // a pen of dry stone between the pond and the last hut, open toward the road
    LinePaint pen("wall", 0, m.W, m.H);
    pen.ring(7, 11, cx - 2, 15);
    pen.set(9 + r.below(std::max(1, cx - 12)), 11, false);
    pen.keep_if(clear);
    pen.tidy();
    v.lines = {fence.line, pickets.line, pen.line};
    return v;
}

}  // namespace

TileMap village_map(uint64_t seed, const Staging& g) { return village_plan(seed, g).ground; }
std::vector<MapLines> village_lines(uint64_t seed, const Staging& g) { return village_plan(seed, g).lines; }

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

// The town: its ground and its houses, laid out together. Its size, the
// column of its quay (the canal begins two corners east of it), and the rows
// of the feet of its three rows of houses (where their streets begin).
const int kTownW = 36, kTownH = 25, kQuay = 31;
const int kTownFeet[3] = {7, 16, 24};

struct TownPlan {
    TileMap ground;
    std::vector<Building> houses;
};

TownPlan town_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kGrass, kCobble, kMosaic, kGlazed };
    TownPlan t{TileMap(kTownW, kTownH, g, seed), {}};
    TileMap& m = t.ground;
    FeatureRng r(seed, salt("town_plan"));
    const auto box = [&](int x0, int y0, int x1, int y1, uint8_t v) {
        for (int j = std::max(0, y0); j <= std::min(m.H, y1); ++j)
            for (int i = std::max(0, x0); i <= std::min(m.W, x1); ++i) m.at(i, j) = v;
    };
    // Grass, and a canal along the east side with a quay of cobbles beside it.
    box(0, 0, m.W, m.H, kGrass);
    box(kQuay, 0, kQuay + 1, m.H, kCobble);
    box(kQuay + 2, 0, m.W, m.H, kWater);
    // Three rows of houses, each with a street of cobbles before it: the
    // houses' fronts stand on its north side. The middle street is the main
    // one, a tile wider. All three cross the canal, and a street from north
    // to south crosses them all.
    const int* feet = kTownFeet;
    box(0, feet[0], m.W, feet[0] + 1, kCobble);
    box(0, feet[1], m.W, feet[1] + 2, kCobble);
    box(0, feet[2], m.W, feet[2] + 1, kCobble);
    box(15, 0, 16, m.H, kCobble);
    // A square of mosaic on the lowest row, where the street from the north
    // comes down to it, and in it a court of glazed tiles.
    box(11, feet[2] - 5, 20, feet[2], kMosaic);
    box(13, feet[2] - 4, 18, feet[2] - 2, kGlazed);
    // The houses: along each row from west to east, of five to eight tiles
    // wide and five to seven deep (houses show their ground at a half, so
    // that is room for wings and a garden), with gardens of up to two tiles
    // between them; none on the streets, the square or the canal.
    for (int row = 0; row < 3; ++row) {
        const int foot = feet[row];
        const int spans[2][2] = {{1, 14}, {17, kQuay}};
        for (const auto& span : spans) {
            const int from = span[0], to = row == 2 ? (span[0] == 1 ? 10 : kQuay) : span[1];
            const int start = row == 2 && span[0] == 17 ? 21 : from;
            int x = start + r.below(2);
            while (x + 5 <= to) {
                // (a house of eight tiles where the row has room for it and one more, else as wide as is left)
                int w = 5 + r.below(3);
                if (to - x >= 8 + 6 && r.chance(0.3)) w = 8;
                if (to - x - w < 5) w = std::min(8, to - x);
                const int h = row == 2 ? 5 + r.below(2) : 5 + r.below(3);
                Building b;
                b.x = x;
                b.y = foot - h;
                b.w = w;
                b.h = h;
                t.houses.push_back(b);
                const int garden = r.below(2);
                const int wider = r.chance(0.15) ? 1 : 0;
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

std::vector<MapLines> town_lines(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kGrass, kCobble };
    const TownPlan t = town_plan(seed, g);
    const TileMap& m = t.ground;
    // A railing along the edge of the quay, where the tiles are half quay and half canal; the bridges break it.
    LinePaint railing("railing", 0, m.W, m.H);
    for (int j = 0; j < m.H; ++j)
        if (m.get(kQuay + 1, j) == kCobble && m.get(kQuay + 1, j + 1) == kCobble && m.get(kQuay + 2, j) == kWater && m.get(kQuay + 2, j + 1) == kWater)
            railing.set(kQuay + 1, j);
    railing.tidy();
    // Pickets across the gardens between the houses of a row, along their fronts; each end goes under a house.
    LinePaint pickets("fence", 1, m.W, m.H);
    for (const Building& a : t.houses)
        for (const Building& b : t.houses) {
            if (b.y + b.h != a.y + a.h || b.x <= a.x) continue;
            bool next = true;  // b is the next house east of a in its row
            for (const Building& c : t.houses)
                if (c.y + c.h == a.y + a.h && c.x > a.x && c.x < b.x) next = false;
            const int gap = b.x - (a.x + a.w);
            if (next && gap >= 1 && gap <= 3) pickets.run(a.x + a.w - 1, a.y + a.h - 1, b.x, a.y + a.h - 1);
        }
    pickets.tidy();
    return {railing.line, pickets.line};
}

namespace {

// A row of cells of rule 90 run for a few steps from a start that is its own mirror image (bits of `h`), with nothing
// beyond either end: a rhythm that is symmetric along its row.
std::vector<uint8_t> rhythm(int n, uint64_t h) {
    std::vector<uint8_t> row(static_cast<std::size_t>(std::max(n, 0)), 0);
    for (int k = 0; k < (n + 1) / 2; ++k)
        if ((h >> (k % 48)) & 1) row[static_cast<std::size_t>(k)] = row[static_cast<std::size_t>(n - 1 - k)] = 1;
    const int steps = 1 + static_cast<int>((h >> 52) % 3);
    for (int s = 0; s < steps; ++s) {
        std::vector<uint8_t> next(row.size(), 0);
        for (int k = 0; k < n; ++k) {
            const int l = k > 0 ? row[static_cast<std::size_t>(k - 1)] : 0, r = k + 1 < n ? row[static_cast<std::size_t>(k + 1)] : 0;
            next[static_cast<std::size_t>(k)] = static_cast<uint8_t>(l ^ r);
        }
        row = next;
    }
    return row;
}

Building an_object(const char* kind, int x, int y, int w, int h) {
    Building b;
    b.kind = kind;
    b.x = x, b.y = y, b.w = w, b.h = h;
    return b;
}

// The tiles of a map that something stands or lies on: buildings, lines, objects.
struct Taken {
    int W, H;
    std::vector<uint8_t> at;
    Taken(int W_, int H_) : W(W_), H(H_), at(static_cast<std::size_t>(W_) * H_, 0) {}
    bool taken(int i, int j) const { return i < 0 || j < 0 || i >= W || j >= H || at[static_cast<std::size_t>(j) * W + i]; }
    void take(int x0, int y0, int x1, int y1) {
        for (int j = std::max(0, y0); j < std::min(H, y1); ++j)
            for (int i = std::max(0, x0); i < std::min(W, x1); ++i) at[static_cast<std::size_t>(j) * W + i] = 1;
    }
    // is a tile free, with no lamp or sign within two tiles of it?
    bool clear(int i, int j, const std::vector<Building>& near) const {
        if (taken(i, j)) return false;
        for (const Building& b : near)
            if (std::abs(b.x - i) <= 2 && std::abs(b.y - j) <= 2) return false;
        return true;
    }
};

}  // namespace

std::vector<Building> town_objects(uint64_t seed, const Staging& g, int architecture) {
    enum : uint8_t { kWater, kDirt, kGrass, kCobble };
    TownPlan t = town_plan(seed, g);
    for (Building& b : t.houses) b.architecture = architecture;  // (their doors are where their architecture puts them)
    const TileMap& m = t.ground;
    Taken taken(m.W, m.H);
    for (const Building& b : t.houses) taken.take(b.x, b.y, b.x + b.w, b.y + b.h);
    for (const MapLines& l : town_lines(seed, g))
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i)
                if (l.on[static_cast<std::size_t>(j) * m.W + i]) taken.take(i, j, i + 1, j + 1);
    FeatureRng r(seed, salt("town_objects"));
    std::vector<Building> out;
    // Signs where the street from the north crosses the two upper streets, at the corners on their south side,
    // pointing along the street toward the canal.
    for (const auto& [i, j, points] : {std::tuple<int, int, int>{14, kTownFeet[0] + 1, 0}, std::tuple<int, int, int>{16, kTownFeet[1] + 2, 1}}) {
        if (!taken.clear(i, j, out)) continue;
        Building sign = an_object("sign", i, j, 1, 1);
        sign.shape = 0;  // an arrow
        sign.roof = points;
        out.push_back(sign);
        taken.take(i, j, i + 1, j + 1);
    }
    // A lamp does not stand before a door: in the columns of the door of a house just north of it (its front at most
    // three rows away), nor in a column either side of them.
    const auto before_door = [&](int i, int j) {
        for (const Building& b : t.houses) {
            if (b.y + b.h > j || b.y + b.h < j - 3 || i < b.x - 1 || i > b.x + b.w) continue;
            const BuildingOpening door = building_openings(b, seed)[0];
            if (i >= door.x0 / 32 - 1 && i <= (door.x1 - 1) / 32 + 1) return true;
        }
        return false;
    };
    // Lamps along a run of tiles, at most one in every `every`, in a rhythm of rule 90 that is symmetric along the run;
    // a lamp that would stand before a door (or too near another) shifts a tile along the run, or takes a dead cell of
    // the rhythm next to it, else it is left out.
    const auto lamps = [&](std::vector<std::pair<int, int>> run, int make, int every) {
        if (static_cast<int>(run.size()) < every) return;
        const int n = (static_cast<int>(run.size()) + every - 1) / every, first = (static_cast<int>(run.size()) - (every * (n - 1) + 1)) / 2;
        const uint64_t h = r.next();
        std::vector<uint8_t> row = rhythm(n, h);
        int lit = 0;
        for (const uint8_t v : row) lit += v;
        if (lit < 2 && n >= 2) row.front() = row.back() = 1;  // a street has a lamp at each end at least
        std::vector<uint8_t> used(row.size(), 0);
        for (int k = 0; k < n; ++k) {
            if (!row[static_cast<std::size_t>(k)]) continue;
            // its own tile, a tile either way along the run, then the tiles of the dead cells either side of it
            const int at = first + every * k;
            std::vector<std::pair<int, int>> tries = {{at, k}, {at + 1, -1}, {at - 1, -1}};
            for (const int c : {k + 1, k - 1})
                if (c >= 0 && c < n && !row[static_cast<std::size_t>(c)]) tries.push_back({first + every * c, c});
            for (const auto& [p, c] : tries) {
                if (p < 0 || p >= static_cast<int>(run.size()) || (c >= 0 && used[static_cast<std::size_t>(c)])) continue;
                const auto [i, j] = run[static_cast<std::size_t>(p)];
                if (before_door(i, j) || !taken.clear(i, j, out)) continue;
                Building lamp = an_object("lamp", i, j, 1, 1);
                lamp.wall = make;
                out.push_back(lamp);
                taken.take(i, j, i + 1, j + 1);
                if (c >= 0) used[static_cast<std::size_t>(c)] = 1;
                break;
            }
        }
    };
    // along the quay, by the railing, between the streets that cross the canal: lanterns, further apart than along a
    // street (they stand one behind another on the screen), none so near the top of the map that its lantern is cut off
    std::vector<std::pair<int, int>> quay;
    for (int j = 3; j <= m.H; ++j) {
        const bool on = j < m.H && m.get(kQuay, j) == kCobble && m.get(kQuay + 1, j) == kCobble && m.get(kQuay, j + 1) == kCobble &&
                        m.get(kQuay + 1, j + 1) == kCobble && m.get(kQuay + 2, j) == kWater && m.get(kQuay + 2, j + 1) == kWater;
        if (on) quay.push_back({kQuay, j});
        else {
            lamps(quay, 0, 4);
            quay.clear();
        }
    }
    // along the south side of the two upper streets, west and east of the street from the north: one kind of lamp to a street
    for (const int row : {kTownFeet[0] + 1, kTownFeet[1] + 2}) {
        const int make = r.chance(0.5) ? 1 : 0;
        for (const auto& [a, b] : {std::pair<int, int>{0, 13}, std::pair<int, int>{17, kQuay - 1}}) {
            std::vector<std::pair<int, int>> run;
            for (int i = a; i <= b; ++i) run.push_back({i, row});
            lamps(run, make, 3);
        }
    }
    return out;
}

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

// The size of the works: room in its yard for a boiler, a tank, an engine and machines.
constexpr int kWorksW = 30, kWorksH = 26;

Plan works_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kWater, kDirt, kConcrete, kTread, kGrating, kIron };
    Plan t{TileMap(kWorksW, kWorksH, g, seed), {}};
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
    const int canal = 22 + r.below(2);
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

// The size of the station: two rows of modules, and below them a yard for its consoles, racks, antennas, coil and
// machines.
constexpr int kStationW = 28, kStationH = 26;

Plan station_plan(uint64_t seed, const Staging& g) {
    enum : uint8_t { kGrating, kHull, kDeck, kTread };
    Plan t{TileMap(kStationW, kStationH, g, seed), {}};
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

namespace {

// Where the works put their canal, their walk and their pit (as works_plan draws them).
struct WorksSite {
    int canal, bridge, pit;
};
WorksSite works_site(uint64_t seed) {
    FeatureRng r(seed, salt("works_plan"));
    WorksSite w;
    w.canal = 22 + r.below(2);
    w.bridge = 12 + r.below(4);
    w.pit = w.bridge > 15 ? 4 + r.below(4) : 20 + r.below(4);
    return w;
}

}  // namespace

namespace {

// What lies and stands in the works' yard, laid out together: the railings, the copper pipes, the goods by the doors
// of the halls, and the boiler, the tank, the engine and the machines that the pipes feed.
struct WorksLayout {
    MapLines railing, pipes;
    std::vector<Building> objects;
};

WorksLayout works_layout(uint64_t seed, const Staging& g, int architecture = 0) {
    enum : uint8_t { kWater, kDirt, kConcrete, kTread, kGrating, kIron };
    Plan t = works_plan(seed, g);
    for (Building& b : t.buildings) b.architecture = architecture;  // (their doors are where their architecture puts them)
    const TileMap& m = t.ground;
    const WorksSite w = works_site(seed);
    // A railing round the grating over the pit, with a gap where the walk comes to it; one along the far bank of the canal.
    LinePaint railing("railing", 0, m.W, m.H);
    railing.ring(w.pit - 1, 11, w.pit + 3, 13);
    railing.set(w.pit + 1, 13, false);
    railing.run(0, w.canal + 1, m.W - 1, w.canal + 1);
    railing.keep_if([&](int i, int j) {
        if (j == w.canal + 1) return m.get(i, j) == kWater && m.get(i + 1, j) == kWater && m.get(i, j + 1) == kDirt && m.get(i + 1, j + 1) == kDirt;
        return corners_on(m, i, j, (1u << kTread) | (1u << kGrating));
    });
    railing.tidy();
    // Pipes across the yard: a main along it, under the apron of the halls, with branches up into two halls (they
    // go in under their fronts); they keep off the walk and the pit, and a branch rises where it meets the main.
    const int main_row = 12;
    LinePaint pipes("pipe", 1, m.W, m.H);
    pipes.run(0, main_row, m.W - 1, main_row);
    const auto walk = [&](int i) { return i >= w.bridge - 1 && i <= w.bridge + 1; };
    const auto pit = [&](int i) { return i >= w.pit - 2 && i <= w.pit + 4; };
    {
        FeatureRng r(seed, salt("works_pipes"));
        for (std::size_t k = 0; k < t.buildings.size() && k < 4; k += 2) {
            const Building& h = t.buildings[k];
            std::vector<int> free;
            for (int x = h.x + 1; x <= h.x + h.w - 2; ++x)
                if (!walk(x) && !pit(x)) free.push_back(x);
            if (free.empty()) continue;
            const int x = free[static_cast<std::size_t>(r.below(static_cast<int>(free.size())))];
            pipes.run(x, main_row, x, h.y + h.h - 1);
        }
    }
    pipes.keep_if([&](int i, int j) {
        if ((walk(i) && j >= 9) || (pit(i) && j >= 10 && j <= 14)) return false;
        return corners_on(m, i, j, (1u << kConcrete) | (1u << kTread));
    });
    pipes.tidy();
    // What is taken: the halls, the lines, the walk.
    Taken taken(m.W, m.H);
    for (const Building& b : t.buildings) taken.take(b.x, b.y, b.x + b.w, b.y + b.h);
    for (int j = 0; j < m.H; ++j)
        for (int i = 0; i < m.W; ++i)
            if (railing.at(i, j) || pipes.at(i, j)) taken.take(i, j, i + 1, j + 1);
    taken.take(w.bridge - 1, 9, w.bridge + 2, m.H);
    WorksLayout out;
    // Goods on the apron by the door of a hall, to one side of it: the way in, a tile either side of the door, stays clear.
    // Most halls have some; if the seed gives none, the first hall where they fit has a pile.
    {
        FeatureRng r(seed, salt("works_goods"));
        struct Pile {
            bool here, left;
            int wide;
        };
        std::vector<Pile> piles;
        bool any = false;
        for (std::size_t k = 0; k < t.buildings.size(); ++k) {
            Pile q;
            q.here = r.chance(0.75);
            q.left = r.chance(0.5);
            q.wide = 2 + r.below(2);  // a pile two or three tiles wide, a tile deep (two rows of cells of a metre: a tile is two metres back)
            any = any || q.here;
            piles.push_back(q);
        }
        if (!any && !piles.empty()) piles.front().here = true;
        for (std::size_t k = 0; k < t.buildings.size(); ++k) {
            const Building& h = t.buildings[k];
            const bool left = piles[k].left;
            const int wide = piles[k].wide, deep = 1;
            if (!piles[k].here) continue;
            const BuildingOpening door = building_openings(h, seed)[0];
            const int d0 = door.x0 / 32 - 1, d1 = (door.x1 - 1) / 32 + 1;  // the door's tiles, and one more each side
            for (const bool side : {left, !left}) {
                // as wide as there is room for, up to `wide`, beside the way in and in front of the hall
                int x0 = side ? std::max(h.x, d0 - wide) : d1 + 1, x1 = side ? d0 : std::min(h.x + h.w, d1 + 1 + wide);
                const int y0 = h.y + h.h, y1 = y0 + deep;
                const auto free = [&](int a, int b) {
                    for (int j = y0; j < y1; ++j)
                        for (int i = a; i < b; ++i)
                            if (taken.taken(i, j)) return false;
                    return b > a;
                };
                while (x1 > x0 && !free(x0, x1)) side ? ++x0 : --x1;
                if (x1 - x0 < 1) continue;
                out.objects.push_back(an_object("goods", x0, y0, x1 - x0, deep));
                taken.take(x0, y0, x1, y1);
                break;
            }
        }
    }
    // The plant in the yard, south of the main: a boiler, a tank, an engine and three machines in a row, their fronts on
    // one line, from the west and the east in turn, a tile apart, off the walk and the pit. A second main runs along
    // the yard in front of them (a row clear before the quay), joined to the first at the edge of the yard; from it a
    // copper branch of a tile comes up to the middle of each one's front and ends there: the pipe meets the machine
    // and runs on into it (see line_grid).
    {
        FeatureRng r(seed, salt("works_plant"));
        struct Want {
            const char* kind;
            int w, h;
        };
        // (a tile is a metre across and two back: a tank as many metres across as its rectangle is wide stands on half as
        // many tiles back, a large boiler, an engine and most machines on one)
        const int boiler_w = 3 + r.below(2);
        const int tank = r.chance(0.3) ? 3 : 2;
        std::vector<Want> wants = {{"boiler", boiler_w, 1}, {"tank", tank, (tank + 1) / 2}, {"engine", 3, 1}};
        static const std::pair<int, int> kMachines[] = {{2, 1}, {3, 1}, {2, 1}, {1, 1}, {3, 1}};
        for (int k = 0; k < 3; ++k) {
            const auto& [mw, mh] = kMachines[r.below(5)];
            wants.push_back({"machine", mw, mh});
        }
        const int front_main = w.canal - 3, front = front_main - 2;
        const auto ground_ok = [&](int i, int j) { return corners_on(m, i, j, (1u << kConcrete) | (1u << kTread)); };
        // the second main, off the walk
        LinePaint lower("pipe", 1, m.W, m.H);
        lower.run(0, front_main, m.W - 1, front_main);
        lower.keep_if([&](int i, int j) { return !walk(i) && !taken.taken(i, j) && ground_ok(i, j); });
        std::vector<Box> placed;
        for (std::size_t k = 0; k < wants.size(); ++k) {
            const Want& want = wants[k];
            const int y = front - want.h + 1;
            if (y < main_row + 2) continue;
            for (int step = 0; step <= m.W - want.w; ++step) {
                const int x = k % 2 == 0 ? step : m.W - want.w - step;
                bool free = true;
                for (int j = y; j < y + want.h && free; ++j)
                    for (int i = x; i < x + want.w && free; ++i) free = !taken.taken(i, j) && !walk(i) && !(pit(i) && j <= 14) && ground_ok(i, j);
                for (const Box& b : placed) free = free && !(x < b.x1 + 1 && b.x0 - 1 < x + want.w && y < b.y1 + 1 && b.y0 - 1 < y + want.h);
                // its branch: from the second main up to its front, in its middle column
                const int col = x + (want.w - 1) / 2;
                free = free && lower.at(col, front_main) && !taken.taken(col, front + 1) && ground_ok(col, front + 1);
                if (!free) continue;
                taken.take(x, y, x + want.w, y + want.h);
                taken.take(col, front + 1, col + 1, front + 2);
                placed.push_back({x, y, x + want.w, y + want.h});
                Building o = an_object(want.kind, x, y, want.w, want.h);
                if (std::string(want.kind) == "boiler") *object_choice(o, "size") = 1;  // a large boiler
                out.objects.push_back(o);
                lower.set(col, front + 1);
                break;
            }
        }
        // joined to the first main at the edge of the yard: up the first column from the west where it can be
        for (int c = 0; c < m.W; ++c) {
            if (!pipes.at(c, main_row) || !lower.at(c, front_main) || walk(c)) continue;
            bool clear = true;
            for (int j = main_row + 1; j < front_main && clear; ++j)
                clear = !taken.taken(c, j) && !(pit(c) && j <= 14) && ground_ok(c, j) && !pipes.at(c - 1, j) && !pipes.at(c + 1, j) && !lower.at(c - 1, j) &&
                        !lower.at(c + 1, j) && !railing.at(c - 1, j) && !railing.at(c + 1, j);
            if (!clear) continue;
            lower.run(c, main_row + 1, c, front_main - 1);
            break;
        }
        lower.tidy();
        for (std::size_t k = 0; k < lower.line.on.size(); ++k)
            if (lower.line.on[k]) pipes.line.on[k] = 1;
    }
    out.railing = railing.line;
    out.pipes = pipes.line;
    return out;
}

}  // namespace

std::vector<MapLines> works_lines(uint64_t seed, const Staging& g) {
    const WorksLayout l = works_layout(seed, g);
    return {l.railing, l.pipes};
}

std::vector<PoleLine> works_poles(uint64_t seed, const Staging& g) {
    (void)g;
    const WorksSite w = works_site(seed);
    // along the far bank of the canal, a pole every five tiles, none on the walk (one that would be stands just past it)
    PoleLine line;
    const int row = kWorksH - 1;
    for (int x = 1; x <= 28; x += 5) {
        const int at = x >= w.bridge - 1 && x <= w.bridge + 2 ? w.bridge + 3 : x;
        if (line.points.empty() || at > line.points.back().first + 2) line.points.push_back({at, row});
    }
    return {line};
}
std::vector<Building> works_buildings(uint64_t seed, const Staging& g) { return works_plan(seed, g).buildings; }

std::vector<Building> works_objects(uint64_t seed, const Staging& g, int architecture) { return works_layout(seed, g, architecture).objects; }
TileMap station_map(uint64_t seed, const Staging& g) { return station_plan(seed, g).ground; }

namespace {

// What lies and stands in the station's yard, laid out together with its conduits.
struct StationLayout {
    MapLines conduits;
    std::vector<Building> objects;
};

StationLayout station_layout(uint64_t seed, const Staging& g) {
    enum : uint8_t { kGrating, kHull, kDeck, kTread };
    const Plan t = station_plan(seed, g);
    const TileMap& m = t.ground;
    // Conduits on the plating: one along the station under its upper deck, with branches down to the lower
    // row of modules (they run in under them) and up along the far side; they keep to the plating.
    LinePaint conduit("conduit", 0, m.W, m.H);
    conduit.run(0, 10, m.W - 1, 10);
    FeatureRng r(seed, salt("station_conduits"));
    for (int k = 0; k < 3; ++k) {
        const int x = 1 + r.below(m.W - 2);
        conduit.run(x, 10, x, 14);
    }
    conduit.run(0, 1, m.W - 1, 1);
    conduit.keep_if([&](int i, int j) { return corners_on(m, i, j, 1u << kHull); });
    conduit.tidy();
    StationLayout out;
    // The yard, south of the lower deck: consoles, racks, antennas, a coil and machines of the station in a row, their
    // fronts on one line, from the west and the east in turn, a tile apart (the coil two, for its arcs), off the deck
    // that runs from north to south. A main conduit runs along the yard in front of them, a row before its edge, and a
    // branch of a tile comes up from it to the middle of each front that takes one (all but an antenna's) and runs on
    // into it (see line_grid): the conduit meets what it feeds.
    {
        FeatureRng p(seed, salt("station_yard"));
        struct Want {
            const char* kind;
            int w, h;
            std::vector<std::pair<const char*, const char*>> choices;
        };
        const int col = [&] {
            for (int i = 0; i < m.W; ++i)
                if (m.get(i, 0) == kDeck && m.get(i + 1, 0) == kDeck) return i;
            return -1;
        }();
        const auto deck = [&](int i) { return col >= 0 && i >= col - 1 && i <= col + 2; };
        std::vector<Want> wants;
        // (a tile is a metre across and two back: each stands on one row of tiles)
        wants.push_back({"console", 2 + p.below(2), 1, {{"size", "large"}}});
        wants.push_back({"machine", 2 + p.below(2), 1, {{"make", "station"}}});
        wants.push_back({"rack", 3 + p.below(2), 1, {}});
        wants.push_back({"antenna", 2, 1, {{"make", "mast"}}});
        wants.push_back({"coil", 1 + p.below(2), 1, {}});
        wants.push_back({"console", 2, 1, {}});
        wants.push_back({"machine", 2, 1, {{"make", "station"}}});
        wants.push_back({"antenna", 1, 1, {{"make", p.chance(0.5) ? "whip" : "array"}}});
        const int front = kStationH - 4, main_row = kStationH - 2;
        const auto ground_ok = [&](int i, int j) { return corners_on(m, i, j, 1u << kHull); };
        LinePaint yard("conduit", 0, m.W, m.H);
        yard.run(0, main_row, m.W - 1, main_row);
        yard.keep_if([&](int i, int j) { return ground_ok(i, j) && !deck(i); });
        std::vector<Box> placed;
        for (std::size_t k = 0; k < wants.size(); ++k) {
            const Want& want = wants[k];
            const int y = front - want.h + 1;
            const bool fed = object_takes_line(want.kind, "conduit");
            const int room = std::string(want.kind) == "coil" ? 2 : 1;  // the tiles kept clear round it
            for (int step = 0; step <= m.W - want.w; ++step) {
                const int x = k % 2 == 0 ? step : m.W - want.w - step;
                bool free = true;
                for (int j = y; j < y + want.h && free; ++j)
                    for (int i = x; i < x + want.w && free; ++i) free = !deck(i) && ground_ok(i, j);
                for (const Box& b : placed) free = free && !(x < b.x1 + room && b.x0 - room < x + want.w);
                const int mid = x + (want.w - 1) / 2;
                if (fed) free = free && yard.at(mid, main_row) && ground_ok(mid, front + 1);
                if (!free) continue;
                placed.push_back({x, y, x + want.w, y + want.h});
                if (std::string(want.kind) == "coil") placed.back().x0 -= 1, placed.back().x1 += 1;  // its arcs want room
                Building b = an_object(want.kind, x, y, want.w, want.h);
                for (const auto& [key, value] : want.choices)
                    for (const BuildingChoice& c : object_choices(want.kind))
                        if (std::string(c.key) == key)
                            for (std::size_t v = 0; v < c.values.size(); ++v)
                                if (std::string(c.values[v]) == value) *object_choice(b, key) = static_cast<int>(v);
                out.objects.push_back(b);
                if (fed) yard.set(mid, front + 1);
                break;
            }
        }
        yard.tidy();
        for (std::size_t k = 0; k < yard.line.on.size(); ++k)
            if (yard.line.on[k]) conduit.line.on[k] = 1;
    }
    out.conduits = conduit.line;
    return out;
}

}  // namespace

std::vector<MapLines> station_lines(uint64_t seed, const Staging& g) { return {station_layout(seed, g).conduits}; }
std::vector<Building> station_objects(uint64_t seed, const Staging& g) { return station_layout(seed, g).objects; }
std::vector<Building> station_buildings(uint64_t seed, const Staging& g) { return station_plan(seed, g).buildings; }
TileMap walled_map(uint64_t seed, const Staging& g) { return walled_plan(seed, g).ground; }

namespace {

// The mine: where its adits, its crossing and its yard lie.
struct MineSite {
    int a1, a2;    // the columns of the tracks from the two adits
    int main;      // the row of the track along the foot of the mesa
    int cross;     // the column of the track that crosses it
    int yard_x;    // the yard of cobbles: from this column to the east edge, from row 11 down
};
MineSite mine_site(uint64_t seed) {
    FeatureRng r(seed, salt("mine_map"));
    MineSite s;
    s.a1 = 3 + r.below(2);
    s.a2 = 8 + r.below(2);
    s.main = 7 + r.below(2);
    s.cross = 12 + r.below(2);
    s.yard_x = 15 + r.below(2);
    return s;
}

}  // namespace

TileMap mine_map(uint64_t seed, const Staging& g) {
    enum : uint8_t { kLava, kDirt, kCracked, kCobble, kMesa };
    TileMap m(22, 14, g, seed);
    const MineSite s = mine_site(seed);
    FeatureRng r(seed, salt("mine_ground"));
    const double kx = 5.0 + r.range(-1.0, 1.0), ky = 11.5 + r.range(-0.5, 0.5);  // a patch of cracked earth
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            uint8_t t = kDirt;
            if (in_ellipse(i, j, kx, ky, 4.0, 2.4) < 1.0) t = kCracked;
            if (i >= s.yard_x && j >= 9) t = kCobble;
            // the mesa along the top, three rows deep and four in places
            if (j <= 2 || (j == 3 && (i < s.a1 - 1 || (i > s.a1 + 2 && i < s.a2 - 1) || i > s.a2 + 6))) t = kMesa;
            m.at(i, j) = t;
        }
    fit_codes(m, badlands_grounds(), g);
    return m;
}

std::vector<MapLines> mine_lines(uint64_t seed, const Staging& g) {
    enum : uint8_t { kLava, kDirt, kCracked, kCobble, kMesa };
    const TileMap m = mine_map(seed, g);
    const MineSite s = mine_site(seed);
    // Tracks from the two adits down to the track along the foot of the mesa, east along it and down into the
    // yard, where a siding leaves it; one more crosses it, from a loading place under the mesa to the field.
    LinePaint rails("rails", 0, m.W, m.H);
    rails.run(s.a1, 4, s.a1, s.main);
    rails.run(s.a2, 4, s.a2, s.main);
    rails.run(s.a1, s.main, s.yard_x + 2, s.main);
    rails.run(s.yard_x + 2, s.main, s.yard_x + 2, m.H - 2);
    rails.run(s.yard_x + 2, 10, m.W - 1, 10);
    rails.run(s.cross, 5, s.cross, 12);
    rails.keep_if([&](int i, int j) { return !corners_on(m, i, j, 1u << kMesa) && m.get(i, j) != kMesa && m.get(i + 1, j) != kMesa; });
    rails.tidy();
    return {rails.line};
}

std::vector<PoleLine> mine_poles(uint64_t seed, const Staging& g) {
    (void)g;
    const MineSite s = mine_site(seed);
    // beside the track along the mesa, a few tiles south of it, up to the track that crosses it; and one from north to
    // south by the east edge, over the siding to the yard (its cross-arms face the viewer, its wires run up the screen)
    return {PoleLine{{{1, s.main + 4}, {s.cross - 2, s.main + 4}}}, PoleLine{{{20, 7}, {20, 13}}}};
}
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
