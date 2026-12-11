#include "spritegen/tiles/scenes.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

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
