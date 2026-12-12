// Tile generator: staged layouts (see staged.hpp).
#include "spritegen/tiles/staged.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <utility>

#include "spritegen/tiles/core.hpp"

namespace spritegen::tiles {

namespace {

enum Stage : uint64_t { kPatch, kStripH, kStripV, kInterior, kWorld };
enum Type : uint64_t { kBlobs, kPattern, kNoise, kSpots, kStones, kBoxes };

typedef std::array<uint64_t, 3> BlockKey;  // material, the request, what and where

uint64_t pack(Type type, Stage stage, const uint8_t* c, int n, int variant) {
    uint64_t p = type | (stage << 4) | (static_cast<uint64_t>(variant) << 8);
    for (int i = 0; i < n; ++i) p |= static_cast<uint64_t>(c[i]) << (16 + 8 * i);
    return p;
}

// A request is a key and its parameters: the same key asked for with other
// parameters gets blocks of its own.
struct Request {
    uint64_t h;
    explicit Request(uint64_t key) : h(mix64(key ^ 0x243F6A8885A308D3ULL)) {}
    Request& with(uint64_t v) {
        h = mix64(h ^ mix64(v + 0x9E3779B97F4A7C15ULL));
        return *this;
    }
    Request& with(int v) { return with(static_cast<uint64_t>(static_cast<int64_t>(v))); }
    Request& with(double v) { return with(std::bit_cast<uint64_t>(v)); }
};

int floor_div(int a, int b) { return (a >= 0 ? a : a - b + 1) / b; }

Grid crop(const Grid& g, int x, int y, int w, int h) {
    Grid out(w, h);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) out.v[static_cast<std::size_t>(j) * w + i] = g.v[static_cast<std::size_t>(y + j) * g.w + x + i];
    return out;
}

// copies `src` into `dst` at (x, y) and marks its cells
void paste(Grid& dst, const Grid& src, int x, int y, Grid& mark) {
    for (int j = 0; j < src.h; ++j)
        for (int i = 0; i < src.w; ++i) {
            const std::size_t k = static_cast<std::size_t>(y + j) * dst.w + x + i;
            dst.v[k] = src.v[static_cast<std::size_t>(j) * src.w + i];
            mark.v[k] = 1;
        }
}

// ---------------------------------------------------------- lattices --

constexpr int kUnit = 1024;  // sites are kept in 1/1024 of a pixel

// Who decides what a site holds. Positions are relative to the owner: to the
// corner, to the first corner of the edge, to the top-left corner of the tile.
enum Owner { kByCorner, kByEdgeH, kByEdgeV, kByTile };
const Stage kStageOf[4] = {kPatch, kStripH, kStripV, kInterior};

struct Site {
    int x = 0, y = 0;
    // Stones: who decides what the stone looks like (the owner of the block
    // the site lies in), and where that owner is, in tiles from this one.
    Owner look = kByCorner;
    int look_x = 0, look_y = 0;
};

struct Lattice {
    std::vector<Site> of[4];  // by owner
    int jx = 0, jy = 0;       // how far a point may lie from its site, along each axis
};

struct Rect {
    int x0, y0, w, h;
};

Rect common(const Rect& a, const Rect& b) {
    const int x0 = std::max(a.x0, b.x0), y0 = std::max(a.y0, b.y0);
    return {x0, y0, std::max(0, std::min(a.x0 + a.w, b.x0 + b.w) - x0), std::max(0, std::min(a.y0 + a.h, b.y0 + b.h) - y0)};
}

// The owner's block.
Rect block_of(const Staging& g, Owner o) {
    const int b = g.band, len = g.T - 2 * b;
    switch (o) {
        case kByCorner: return {-b, -b, 2 * b, 2 * b};
        case kByEdgeH: return {b, -b, len, 2 * b};
        case kByEdgeV: return {-b, b, 2 * b, len};
        default: return {b, b, len, len};
    }
}

// Where every tile that needs to know which stone a cell belongs to knows the
// owner: the cells its seeds may claim.
Rect domain_of(const Staging& g, Owner o) {
    const int b = g.band, far = g.T - b, len = g.T - 2 * b;
    switch (o) {
        case kByCorner: return {-far, -far, 2 * far, 2 * far};
        case kByEdgeH: return {b, -far, len, 2 * far};
        case kByEdgeV: return {-far, b, 2 * far, len};
        default: return {b, b, len, len};
    }
}

// Where every tile that shows a cell, or smooths toward it, knows the owner:
// the cells of the stones whose looks it decides.
Rect shown_of(const Staging& g, Owner o) {
    const int s = g.smooth, far = 4 * g.T, len = g.T - 2 * s;
    switch (o) {
        case kByCorner: return {-far, -far, 2 * far, 2 * far};
        case kByEdgeH: return {s, -far, len, 2 * far};
        case kByEdgeV: return {-far, s, 2 * far, len};
        default: return {s, s, len, len};
    }
}

// How far the seeds of stones stray, in sixteenths of the room they have
// before a stone could meet the limit of what its seed may claim. A little
// over 16 gives livelier stones, and a stone in three is confined along one
// cell of its outline.
constexpr int kStoneJitter = 18;
// Stones grow at different speeds, by up to this much in 1024 either way: some
// end up larger than their neighbours.
constexpr int kStoneSpread = 150;

// Seeds of stones: nx x ny sites per tile, in rows; with an even number of
// rows every other row is moved half a site sideways, so that a stone has six
// neighbours. A site whose stone lies between the patches, with room to
// spare, can belong to an edge (or, if that holds both ways, to the tile);
// the others belong to the corners. What a stone looks like is decided by
// the owner of the block its site lies in, if the stone fits where that owner
// is known. `jitter` scales how far the seeds stray, in sixteenths.
Lattice stone_lattice(const Staging& g, int nx, int ny, int jitter) {
    Lattice out;
    const int T = g.T * kUnit, lo = g.band * kUnit, hi = (g.T - g.band) * kUnit;
    const int px = T / nx, py = T / ny;
    const int near = g.smooth * kUnit, far = (g.T - g.smooth) * kUnit;
    // A seed strays at most a quarter of the way to the next one in its row,
    // and a little more than that toward the next row.
    int room_x = px / 4, room_y = py * 5 / 16;
    for (int l = 0; l < ny; ++l) {
        const int v = (2 * l + 1) * T / (2 * ny);
        const int shift = (ny % 2 == 0 && l % 2 == 1) ? px / 2 : 0;
        for (int k = 0; k < nx; ++k) {
            const int u = ((2 * k + 1) * T / (2 * nx) + shift) % T;
            // room between the stone and the ends of [from, to)
            const auto spare = [](int at, int pitch, int from, int to) { return std::min(at - pitch / 2 - from, to - (at + pitch / 2)); };
            const bool mx = spare(u, px, lo, hi) >= kUnit, my = spare(v, py, lo, hi) >= kUnit;
            const int cx = u < T / 2 ? 0 : T, cy = v < T / 2 ? 0 : T;  // the nearest corner
            const Owner owner = mx && my ? kByTile : (mx ? kByEdgeH : (my ? kByEdgeV : kByCorner));
            const int ox = owner == kByCorner || owner == kByEdgeV ? cx : 0, oy = owner == kByCorner || owner == kByEdgeH ? cy : 0;
            // the block the site lies in
            const int bx = u < lo ? 0 : (u >= hi ? 2 : 1), by = v < lo ? 0 : (v >= hi ? 2 : 1);
            Owner look = bx == 1 && by == 1 ? kByTile : (bx == 1 ? kByEdgeH : (by == 1 ? kByEdgeV : kByCorner));
            const bool fits_x = spare(u, px, near, far) >= kUnit, fits_y = spare(v, py, near, far) >= kUnit;
            if ((look == kByTile && !(fits_x && fits_y)) || (look == kByEdgeH && !fits_x) || (look == kByEdgeV && !fits_y)) look = owner;
            const int ax = look == kByCorner || look == kByEdgeV ? (bx == 2 ? T : 0) : 0, ay = look == kByCorner || look == kByEdgeH ? (by == 2 ? T : 0) : 0;
            Site site;
            site.x = u - ox;
            site.y = v - oy;
            site.look = look;
            site.look_x = look == owner ? 0 : (ax - ox) / T;
            site.look_y = look == owner ? 0 : (ay - oy) / T;
            out.of[owner].push_back(site);
            if (mx) room_x = std::min(room_x, spare(u, px, lo, hi));
            if (my) room_y = std::min(room_y, spare(v, py, lo, hi));
            if (look == kByTile || look == kByEdgeH) room_x = std::min(room_x, spare(u, px, near, far));
            if (look == kByTile || look == kByEdgeV) room_y = std::min(room_y, spare(v, py, near, far));
        }
    }
    out.jx = std::max(0, room_x) * jitter / 16;
    out.jy = std::max(0, room_y) * jitter / 16;
    return out;
}

// Anchors of stamped elements: n x n sites per tile, each row moved sideways
// against the one above it. A site belongs to the block its centre lies in.
Lattice spot_lattice(const Staging& g, int n) {
    Lattice out;
    const int T = g.T * kUnit, lo = g.band * kUnit, hi = (g.T - g.band) * kUnit, pitch = T / n;
    out.jx = out.jy = pitch / 4;
    for (int l = 0; l < n; ++l) {
        const int v = (2 * l + 1) * T / (2 * n);
        const int shift = (l * (n / 2) % n) * pitch / n;
        for (int k = 0; k < n; ++k) {
            const int u = ((2 * k + 1) * T / (2 * n) + shift) % T;
            const int bx = u < lo ? 0 : (u >= hi ? 2 : 1), by = v < lo ? 0 : (v >= hi ? 2 : 1);
            const int cx = bx == 2 ? T : 0, cy = by == 2 ? T : 0;
            Site site;
            site.x = bx == 1 ? u : u - cx;
            site.y = by == 1 ? v : v - cy;
            out.of[bx == 1 && by == 1 ? kByTile : (bx == 1 ? kByEdgeH : (by == 1 ? kByEdgeV : kByCorner))].push_back(site);
        }
    }
    return out;
}

// An anchor or a seed, in pixels, relative to its owner.
struct Pt {
    int x = 0, y = 0;
    uint64_t id = 0;  // a random value that belongs to it
};

// ------------------------------------------------------------ stones --

struct StoneSeed {
    Pt at;                       // id: settles equal costs
    int home_x = 0, home_y = 0;  // the pixel of the owner's block nearest to it
    Rect d;                      // the cells it may claim
    std::vector<int32_t> cost;   // of reaching each of them
    Owner look = kByCorner;      // who decides what the stone looks like,
    int look_x = 0, look_y = 0;  //   in tiles from the seed's owner,
    uint64_t look_key = 0;       //   and the seed's name there
};

struct StoneBlock {
    std::vector<StoneSeed> seeds;
};

int64_t isqrt64(int64_t v) {
    int64_t r = 0;
    while ((r + 1) * (r + 1) <= v) ++r;
    return r;
}

// The cost of reaching every cell of `d` from (sx, sy) without leaving `d`.
// `field` holds the extra cost of entering a cell; it repeats every T cells.
// `weight` scales all costs, in 1/1024: below 1024 the stone grows faster.
std::vector<int32_t> costs_from(int sx, int sy, const Rect& d, const std::vector<int32_t>& field, int T, const RaceParams& p, int weight) {
    static const int kDx8[8] = {1, 1, 0, -1, -1, -1, 0, 1}, kDy8[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    std::vector<int32_t> cost(static_cast<std::size_t>(d.w) * d.h, std::numeric_limits<int32_t>::max());
    const int32_t step[3] = {p.step_x, p.step_y,
                             static_cast<int32_t>(isqrt64(static_cast<int64_t>(p.step_x) * p.step_x + static_cast<int64_t>(p.step_y) * p.step_y))};
    typedef std::pair<int32_t, int32_t> Item;  // cost, cell
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
    const int32_t start = (sy - d.y0) * d.w + (sx - d.x0);
    cost[static_cast<std::size_t>(start)] = 0;
    queue.push({0, start});
    while (!queue.empty()) {
        const Item it = queue.top();
        queue.pop();
        if (it.first != cost[static_cast<std::size_t>(it.second)]) continue;  // overtaken since
        const int x = it.second % d.w, y = it.second / d.w;
        for (int k = 0; k < 8; ++k) {
            const int nx = x + kDx8[k], ny = y + kDy8[k];
            if (nx < 0 || ny < 0 || nx >= d.w || ny >= d.h) continue;
            const std::size_t j = static_cast<std::size_t>(ny) * d.w + nx;
            const int32_t extra = field[static_cast<std::size_t>(wrapi(d.y0 + ny, T)) * T + wrapi(d.x0 + nx, T)];
            const int32_t c = it.first + (step[(k & 1) ? 2 : (kDx8[k] != 0 ? 0 : 1)] + extra) * weight / 1024;
            if (c < cost[j]) {
                cost[j] = c;
                queue.push({c, static_cast<int32_t>(j)});
            }
        }
    }
    return cost;
}

}  // namespace

// ============================================================= stagings ==

const std::vector<int>& tile_sizes() {
    static const std::vector<int> sizes = {16, 24, 32};
    return sizes;
}

bool is_tile_size(int T) { return T == 16 || T == 24 || T == 32; }

Staging staging_for(int T) {
    Staging g;
    g.T = T;
    g.band = T / 4;
    g.smooth = T <= 16 ? 0 : (T <= 24 ? 2 : 3);
    return g;
}

// ============================================================== source ==

struct StagedSource::Impl {
    Staging g;
    uint64_t seed = 1;
    std::map<BlockKey, Grid> grids;
    std::map<BlockKey, std::vector<Pt>> points;
    std::map<BlockKey, StoneBlock> stones;
    std::map<BlockKey, std::vector<int32_t>> costs;

    FeatureRng rng(uint64_t material, uint64_t key, uint64_t packed) const {
        return FeatureRng(seed, salt("tile_staged")).fork(material).fork(key).fork(packed);
    }

    // ------------------------------------------- fields from automata --

    struct Field {
        uint64_t material = 0, key = 0;
        Type type = kBlobs;
        LifeRule rule;
        TuringParams turing;
        double density = 0.5;
        int steps = 0;
    };

    // on a torus; the cells marked in `fixed` hold their values
    static Grid run(const Field& f, Grid g, const Grid* fixed) {
        return f.type == kBlobs ? life_like(std::move(g), f.rule, f.steps, true, fixed)
                                : activator_inhibitor(std::move(g), f.turing, f.steps, true, fixed);
    }

    // What a later stage starts from, before the blocks it must meet are put
    // in. A pattern settles on its own first: beside blocks that have already
    // thinned out, fresh noise would be inhibited less than it is elsewhere
    // and leave a crowd of spots along their border.
    Grid start(const Field& f, int w, int h, uint64_t id) const {
        Grid g = random_grid(w, h, f.density, rng(f.material, f.key, id));
        return f.type == kPattern ? run(f, std::move(g), nullptr) : g;
    }

    // A patch is the middle of a torus twice its size.
    const Grid& patch(const Field& f, uint8_t code) {
        const uint64_t id = pack(f.type, kPatch, &code, 1, 0);
        const BlockKey k{f.material, f.key, id};
        const auto it = grids.find(k);
        if (it != grids.end()) return it->second;
        const int b2 = 2 * g.band, m = g.band, n = b2 + 2 * m;
        const Grid grown = run(f, random_grid(n, n, f.density, rng(f.material, f.key, id)), nullptr);
        return grids.emplace(k, crop(grown, m, m, b2, b2)).first->second;
    }

    // A strip grows between its two patches. Beside it, where the interiors
    // of two tiles will lie, there is scratch space that is thrown away.
    const Grid& strip(const Field& f, bool vertical, uint8_t c1, uint8_t c2) {
        const uint8_t c[2] = {c1, c2};
        const uint64_t id = pack(f.type, vertical ? kStripV : kStripH, c, 2, 0);
        const BlockKey k{f.material, f.key, id};
        const auto it = grids.find(k);
        if (it != grids.end()) return it->second;
        const Grid& A = patch(f, c1);
        const Grid& B = patch(f, c2);
        const int b2 = 2 * g.band, m = g.band, along = g.T + b2, across = b2 + 2 * m, len = g.T - b2;
        const int w = vertical ? across : along, h = vertical ? along : across;
        Grid from = start(f, w, h, id);
        Grid fixed(w, h);
        paste(from, A, vertical ? m : 0, vertical ? 0 : m, fixed);
        paste(from, B, vertical ? m : g.T, vertical ? g.T : m, fixed);
        const Grid grown = run(f, std::move(from), &fixed);
        return grids.emplace(k, vertical ? crop(grown, m, b2, b2, len) : crop(grown, b2, m, len, b2)).first->second;
    }

    // An interior grows inside its frame of four patches and four strips.
    const Grid& interior(const Field& f, const uint8_t c[4], int variant) {
        const uint64_t id = pack(f.type, kInterior, c, 4, variant);
        const BlockKey k{f.material, f.key, id};
        const auto it = grids.find(k);
        if (it != grids.end()) return it->second;
        const int b2 = 2 * g.band, n = g.T + b2, len = g.T - b2;
        Grid from = start(f, n, n, id);
        Grid fixed(n, n);
        paste(from, patch(f, c[0]), 0, 0, fixed);
        paste(from, patch(f, c[1]), g.T, 0, fixed);
        paste(from, patch(f, c[2]), 0, g.T, fixed);
        paste(from, patch(f, c[3]), g.T, g.T, fixed);
        paste(from, strip(f, false, c[0], c[1]), b2, 0, fixed);
        paste(from, strip(f, false, c[2], c[3]), b2, g.T, fixed);
        paste(from, strip(f, true, c[0], c[2]), 0, b2, fixed);
        paste(from, strip(f, true, c[1], c[3]), g.T, b2, fixed);
        const Grid grown = run(f, std::move(from), &fixed);
        return grids.emplace(k, crop(grown, b2, b2, len, len)).first->second;
    }

    // ------------------------------------------------------------ noise --

    const Grid& noise(uint64_t material, uint64_t key, Stage stage, const uint8_t* c, int n, int variant, int w, int h) {
        const uint64_t id = pack(kNoise, stage, c, n, variant);
        const BlockKey k{material, key, id};
        const auto it = grids.find(k);
        if (it != grids.end()) return it->second;
        Grid out(w, h);
        FeatureRng r = rng(material, key, id);
        for (auto& v : out.v) v = static_cast<uint8_t>(r.next() >> 56);
        return grids.emplace(k, std::move(out)).first->second;
    }

    // ---------------------------------------------------------- anchors --

    struct Anchors {
        uint64_t material = 0, key = 0;
        int n = 1;           // sites per tile, each way
        int fw = 1, fh = 1;  // the footprint of the elements
    };

    // The anchors an owner decides: one per site, the top-left corner of a
    // footprint that is centred near the site.
    const std::vector<Pt>& anchors(const Anchors& q, Owner o, const uint8_t* c, int nc, int variant) {
        const uint64_t id = pack(kSpots, kStageOf[o], c, nc, variant);
        const BlockKey k{q.material, q.key, id};
        const auto it = points.find(k);
        if (it != points.end()) return it->second;
        const Lattice lat = spot_lattice(g, q.n);
        const FeatureRng base = rng(q.material, q.key, id);
        // (and two pixels at least: what is drawn around an element, its
        // shadow or its rim, reaches that far, smoothed or not)
        const int clear = std::max(g.smooth, 2);
        const int lo = clear, hi = g.T - clear;
        std::vector<Pt> out;
        for (std::size_t i = 0; i < lat.of[o].size(); ++i) {
            FeatureRng r = base.fork(i);
            const int cx = lat.of[o][i].x + r.below(2 * lat.jx + 1) - lat.jx, cy = lat.of[o][i].y + r.below(2 * lat.jy + 1) - lat.jy;
            Pt p{floor_div(cx + kUnit / 2, kUnit) - q.fw / 2, floor_div(cy + kUnit / 2, kUnit) - q.fh / 2, r.next()};
            // An edge's elements stay clear of the tiles beyond its corners, a
            // tile's own of every other tile: those do not know of them. (An
            // element too large for that can only sit on a corner.)
            if (o == kByEdgeH || o == kByTile) {
                if (q.fw > hi - lo) continue;
                p.x = std::clamp(p.x, lo, hi - q.fw);
            }
            if (o == kByEdgeV || o == kByTile) {
                if (q.fh > hi - lo) continue;
                p.y = std::clamp(p.y, lo, hi - q.fh);
            }
            out.push_back(p);
        }
        return points.emplace(k, std::move(out)).first->second;
    }

    // ----------------------------------------------------------- stones --

    struct Race {
        uint64_t material = 0, key = 0;
        int nx = 3, ny = 3;  // seeds per tile
        RaceParams race;
    };

    // The extra cost of entering a cell: the same in every tile.
    const std::vector<int32_t>& roughness(const Race& q) {
        const uint64_t id = pack(kStones, kWorld, nullptr, 0, 0);
        const BlockKey k{q.material, q.key, id};
        const auto it = costs.find(k);
        if (it != costs.end()) return it->second;
        std::vector<int32_t> out(static_cast<std::size_t>(g.T) * g.T, 0);
        const FeatureRng r = rng(q.material, q.key, id);
        if (q.race.jitter > 0)
            for (std::size_t i = 0; i < out.size(); ++i) out[i] = r.fork(i).below(q.race.jitter + 1);
        return costs.emplace(k, std::move(out)).first->second;
    }

    // The seeds an owner decides, and what each would pay to reach the cells
    // it may claim.
    const StoneBlock& stone_block(const Race& q, Owner o, const uint8_t* c, int nc, int variant) {
        const uint64_t id = pack(kStones, kStageOf[o], c, nc, variant);
        const BlockKey k{q.material, q.key, id};
        const auto it = stones.find(k);
        if (it != stones.end()) return it->second;
        const std::vector<int32_t>& field = roughness(q);
        const Lattice lat = stone_lattice(g, q.nx, q.ny, kStoneJitter);
        const FeatureRng base = rng(q.material, q.key, id);
        const Rect home = block_of(g, o);
        StoneBlock out;
        for (std::size_t i = 0; i < lat.of[o].size(); ++i) {
            const Site& site = lat.of[o][i];
            FeatureRng r = base.fork(i);
            const int sx = site.x + r.below(2 * lat.jx + 1) - lat.jx, sy = site.y + r.below(2 * lat.jy + 1) - lat.jy;
            StoneSeed s;
            Rect shown = shown_of(g, site.look);
            shown.x0 += site.look_x * g.T;
            shown.y0 += site.look_y * g.T;
            s.d = common(domain_of(g, o), shown);
            s.at.x = std::clamp(floor_div(sx, kUnit), s.d.x0, s.d.x0 + s.d.w - 1);
            s.at.y = std::clamp(floor_div(sy, kUnit), s.d.y0, s.d.y0 + s.d.h - 1);
            s.at.id = r.next();
            s.home_x = std::clamp(s.at.x, home.x0, home.x0 + home.w - 1);
            s.home_y = std::clamp(s.at.y, home.y0, home.y0 + home.h - 1);
            s.cost = costs_from(s.at.x, s.at.y, s.d, field, g.T, q.race, 1024 + r.below(2 * kStoneSpread + 1) - kStoneSpread);
            s.look = site.look;
            s.look_x = site.look_x;
            s.look_y = site.look_y;
            // the site as seen from the owner of its looks
            s.look_key = (static_cast<uint64_t>(static_cast<uint32_t>(site.x - site.look_x * g.T * kUnit)) << 32) |
                         static_cast<uint32_t>(site.y - site.look_y * g.T * kUnit);
            out.seeds.push_back(std::move(s));
        }
        return stones.emplace(k, std::move(out)).first->second;
    }

    // What the owner of a stone's looks calls it.
    uint64_t look_id(const Race& q, Owner o, const uint8_t* c, int nc, int variant, uint64_t look_key) const {
        return rng(q.material, q.key, pack(kStones, kStageOf[o], c, nc, variant)).fork(0x5EED).fork(look_key).next();
    }
};

StagedSource::StagedSource(const Staging& g, uint64_t seed) : impl_(new Impl) {
    impl_->g = g;
    impl_->seed = seed;
}

StagedSource::~StagedSource() = default;

const Staging& StagedSource::staging() const { return impl_->g; }
uint64_t StagedSource::seed() const { return impl_->seed; }

// ================================================================ maps ==

CodeMap::CodeMap(int W_, int H_, bool wrap_) : W(W_), H(H_), wrap(wrap_) {
    code.assign(static_cast<std::size_t>(cols()) * rows(), 0);
    variant.assign(static_cast<std::size_t>(W) * H, 0);
}

std::size_t CodeMap::corner(int i, int j) const {
    if (wrap) return static_cast<std::size_t>(wrapi(j, H)) * W + wrapi(i, W);
    return static_cast<std::size_t>(std::clamp(j, 0, H)) * (W + 1) + std::clamp(i, 0, W);
}

std::size_t CodeMap::tile(int i, int j) const {
    if (wrap) return static_cast<std::size_t>(wrapi(j, H)) * W + wrapi(i, W);
    return static_cast<std::size_t>(std::clamp(j, 0, H - 1)) * W + std::clamp(i, 0, W - 1);
}

CodeMap hashed_codes(int W, int H, bool wrap, const Staging& g, uint64_t seed) {
    CodeMap m(W, H, wrap);
    const FeatureRng base(seed, salt("tile_codes"));
    const auto at = [](int i, int j) { return (static_cast<uint64_t>(static_cast<uint32_t>(j)) << 32) | static_cast<uint32_t>(i); };
    const auto drawn = [&](int i, int j) { return base.fork(1).fork(at(i, j)).below(g.codes); };
    for (int j = 0; j < m.rows(); ++j)
        for (int i = 0; i < m.cols(); ++i) {
            int code = drawn(i, j);
            if ((i + j) & 1) {
                // Every other corner, in a chequer pattern, avoids the codes
                // of its four neighbours if it can: no two corners side by
                // side are alike then, and neither is what is drawn at them.
                const auto beside = [&](int di, int dj) { return wrap ? drawn(wrapi(i + di, W), wrapi(j + dj, H)) : drawn(i + di, j + dj); };
                const int next[4] = {beside(-1, 0), beside(1, 0), beside(0, -1), beside(0, 1)};
                for (int tries = 0; tries < g.codes; ++tries) {
                    if (code != next[0] && code != next[1] && code != next[2] && code != next[3]) break;
                    code = (code + 1) % g.codes;
                }
            }
            m.code[m.corner(i, j)] = static_cast<uint8_t>(code);
        }
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) m.variant[m.tile(i, j)] = static_cast<uint8_t>(base.fork(2).fork(at(i, j)).below(g.variants));
    return m;
}

CodeMap tile_codes(const CodeMap& m, int i, int j) {
    CodeMap t(1, 1, false);
    t.code = {m.code_at(i, j), m.code_at(i + 1, j), m.code_at(i, j + 1), m.code_at(i + 1, j + 1)};
    t.variant = {m.variant_at(i, j)};
    return t;
}

// ============================================================== layout ==

StagedLayout::StagedLayout(StagedSource& source, uint64_t material, const CodeMap& map) : source_(source), material_(material), map_(map) {
    const Staging& g = source.staging();
    tile_ = g.T;
    wrap_ = map.wrap;
    w_ = map.W * g.T + (wrap_ ? 0 : 2 * g.band);
    h_ = map.H * g.T + (wrap_ ? 0 : 2 * g.band);
    ox_ = oy_ = wrap_ ? 0 : -g.band;
}

// a block with its top-left cell at (wx, wy) in the world
void StagedLayout::put(Grid& out, const Grid& block, int wx, int wy) const {
    for (int y = 0; y < block.h; ++y)
        for (int x = 0; x < block.w; ++x) {
            const int cx = wx + x - ox_, cy = wy + y - oy_;
            if (wrap_) out.at(cx, cy) = block.v[static_cast<std::size_t>(y) * block.w + x];
            else if (out.inside(cx, cy)) out.v[static_cast<std::size_t>(cy) * out.w + cx] = block.v[static_cast<std::size_t>(y) * block.w + x];
        }
}

namespace {

// Calls back for every block of a map: patch(i, j) for the corners,
// strip(i, j, vertical) for the edges that start at corner (i, j), and
// interior(i, j) for the tiles.
template <class P, class S, class I>
void for_blocks(const CodeMap& m, P patch, S strip, I interior) {
    for (int j = 0; j < m.rows(); ++j)
        for (int i = 0; i < m.cols(); ++i) patch(i, j);
    for (int j = 0; j < m.rows(); ++j)
        for (int i = 0; i < m.W; ++i) strip(i, j, false);
    for (int j = 0; j < m.H; ++j)
        for (int i = 0; i < m.cols(); ++i) strip(i, j, true);
    for (int j = 0; j < m.H; ++j)
        for (int i = 0; i < m.W; ++i) interior(i, j);
}

void corner_codes(const CodeMap& m, int i, int j, uint8_t c[4]) {
    c[0] = m.code_at(i, j);
    c[1] = m.code_at(i + 1, j);
    c[2] = m.code_at(i, j + 1);
    c[3] = m.code_at(i + 1, j + 1);
}

}  // namespace

template <class Field>
Grid StagedLayout::field(const Field& f) {
    StagedSource::Impl& s = *source_.impl_;
    const int T = s.g.T, b = s.g.band;
    Grid out(w_, h_);
    for_blocks(
        map_, [&](int i, int j) { put(out, s.patch(f, map_.code_at(i, j)), i * T - b, j * T - b); },
        [&](int i, int j, bool vertical) {
            const uint8_t c1 = map_.code_at(i, j), c2 = vertical ? map_.code_at(i, j + 1) : map_.code_at(i + 1, j);
            put(out, s.strip(f, vertical, c1, c2), i * T + (vertical ? -b : b), j * T + (vertical ? b : -b));
        },
        [&](int i, int j) {
            uint8_t c[4];
            corner_codes(map_, i, j, c);
            put(out, s.interior(f, c, map_.variant_at(i, j)), i * T + b, j * T + b);
        });
    return out;
}

Grid StagedLayout::blobs(uint64_t key, const LifeRule& rule, double density, int steps) {
    StagedSource::Impl::Field f;
    f.material = material_;
    f.key = Request(key).with(static_cast<int>(rule.born)).with(static_cast<int>(rule.survive)).with(static_cast<int>(rule.von_neumann)).with(density).with(steps).h;
    f.type = kBlobs;
    f.rule = rule;
    f.density = density;
    f.steps = steps;
    return field(f);
}

Grid StagedLayout::pattern(uint64_t key, const TuringParams& p, double density, int steps) {
    StagedSource::Impl::Field f;
    f.material = material_;
    f.key = Request(key).with(p.r1).with(p.r2).with(p.ratio).with(p.stretch_x).with(p.stretch_y).with(p.inhibit_x).with(p.inhibit_y).with(density).with(steps).h;
    f.type = kPattern;
    f.turing = p;
    f.density = density;
    f.steps = steps;
    return field(f);
}

Grid StagedLayout::noise(uint64_t key) {
    StagedSource::Impl& s = *source_.impl_;
    const int T = s.g.T, b = s.g.band, len = T - 2 * b;
    Grid out(w_, h_);
    for_blocks(
        map_,
        [&](int i, int j) {
            const uint8_t c = map_.code_at(i, j);
            put(out, s.noise(material_, key, kPatch, &c, 1, 0, 2 * b, 2 * b), i * T - b, j * T - b);
        },
        [&](int i, int j, bool vertical) {
            const uint8_t c[2] = {map_.code_at(i, j), vertical ? map_.code_at(i, j + 1) : map_.code_at(i + 1, j)};
            if (vertical) put(out, s.noise(material_, key, kStripV, c, 2, 0, 2 * b, len), i * T - b, j * T + b);
            else put(out, s.noise(material_, key, kStripH, c, 2, 0, len, 2 * b), i * T + b, j * T - b);
        },
        [&](int i, int j) {
            uint8_t c[4];
            corner_codes(map_, i, j, c);
            put(out, s.noise(material_, key, kInterior, c, 4, map_.variant_at(i, j), len, len), i * T + b, j * T + b);
        });
    return out;
}

namespace {

// Calls back for every owner of a map with its codes and the world position
// of its origin: f(owner, codes, how many, variant, x, y).
template <class F>
void for_owners(const CodeMap& m, int T, F f) {
    for_blocks(
        m,
        [&](int i, int j) {
            const uint8_t c = m.code_at(i, j);
            f(kByCorner, &c, 1, 0, i * T, j * T);
        },
        [&](int i, int j, bool vertical) {
            const uint8_t c[2] = {m.code_at(i, j), vertical ? m.code_at(i, j + 1) : m.code_at(i + 1, j)};
            f(vertical ? kByEdgeV : kByEdgeH, c, 2, 0, i * T, j * T);
        },
        [&](int i, int j) {
            uint8_t c[4];
            corner_codes(m, i, j, c);
            f(kByTile, c, 4, m.variant_at(i, j), i * T, j * T);
        });
}

}  // namespace

std::vector<Spot> StagedLayout::spots(uint64_t key, double min_dist, int fw, int fh) {
    StagedSource::Impl& s = *source_.impl_;
    StagedSource::Impl::Anchors q;
    q.material = material_;
    // as many sites as come closest to one anchor per min_dist x min_dist, and a little more room
    q.n = std::clamp(static_cast<int>(s.g.T / (1.25 * min_dist) + 0.5), 1, s.g.T / 2);
    q.fw = fw;
    q.fh = fh;
    q.key = Request(key).with(q.n).with(fw).with(fh).h;
    std::vector<Spot> out;
    for_owners(map_, s.g.T, [&](Owner o, const uint8_t* c, int nc, int variant, int wx, int wy) {
        for (const Pt& p : s.anchors(q, o, c, nc, variant)) {
            int x = wx + p.x - ox_, y = wy + p.y - oy_;
            if (wrap_) {
                x = wrapi(x, w_);
                y = wrapi(y, h_);
            } else if (x + fw <= 0 || y + fh <= 0 || x >= w_ || y >= h_) {
                continue;  // nothing of it shows
            }
            out.push_back({x, y, p.id, o == kByCorner ? 0 : (o == kByTile ? 2 : 1)});
        }
    });
    std::sort(out.begin(), out.end(), [](const Spot& a, const Spot& b) {
        if (a.id != b.id) return a.id < b.id;
        return a.y != b.y ? a.y < b.y : a.x < b.x;  // the same block in two places
    });
    return out;
}

Stones StagedLayout::stones(uint64_t key, const SeedParams& sp, const RaceParams& rp) {
    StagedSource::Impl& s = *source_.impl_;
    const int T = s.g.T;
    StagedSource::Impl::Race q;
    q.material = material_;
    // Seeds scattered at these distances lie about 1.2 mean distances apart.
    // The lattice takes the number of sites per row that comes closest, and
    // rows as close as in a honeycomb: an even number of them, so that every
    // other row can be moved sideways.
    const double pitch = 0.6 * (sp.min_dist + sp.max_dist);
    q.nx = std::clamp(static_cast<int>(T / (pitch * sp.stretch_x) + 0.5), 1, T / 2);
    q.ny = std::clamp(2 * static_cast<int>(T / (0.866 * pitch) / 2 + 0.5), 2, T / 2);
    q.race = rp;
    q.key = Request(key).with(q.nx).with(q.ny).with(rp.jitter).with(rp.step_x).with(rp.step_y).h;

    // The id of a stone comes from the owner of its looks. A layout that does
    // not hold that owner shows nothing of the stone, or only what lies
    // beyond the reach of its smoothing, and calls it something else.
    const auto look_id = [&](const StoneSeed& seed, Owner o, const uint8_t* c, int nc, int variant, int i, int j) {
        if (seed.look == o) return s.look_id(q, o, c, nc, variant, seed.look_key);
        const int li = i + seed.look_x, lj = j + seed.look_y;
        const bool in_x = li >= 0 && li < map_.W, in_y = lj >= 0 && lj < map_.H;
        if (seed.look == kByEdgeH && (wrap_ || (in_x && lj >= 0 && lj <= map_.H))) {
            const uint8_t e[2] = {map_.code_at(li, lj), map_.code_at(li + 1, lj)};
            return s.look_id(q, kByEdgeH, e, 2, 0, seed.look_key);
        }
        if (seed.look == kByEdgeV && (wrap_ || (in_y && li >= 0 && li <= map_.W))) {
            const uint8_t e[2] = {map_.code_at(li, lj), map_.code_at(li, lj + 1)};
            return s.look_id(q, kByEdgeV, e, 2, 0, seed.look_key);
        }
        if (seed.look == kByTile && (wrap_ || (in_x && in_y))) {
            uint8_t e[4];
            corner_codes(map_, li, lj, e);
            return s.look_id(q, kByTile, e, 4, map_.variant_at(li, lj), seed.look_key);
        }
        return mix64(seed.at.id ^ 0x6C6F6F6B73ULL);
    };

    Stones out;
    out.labels = Labels(w_, h_);
    out.id.assign(1, 0);
    out.home_x.assign(1, 0);
    out.home_y.assign(1, 0);
    // A cell goes to the seed that reaches it at the least cost. Equal costs
    // are settled by the seeds' ids, and between two copies of one seed by
    // where they lie as seen from the cell: in the same way in every layout.
    const std::size_t cells = out.labels.v.size();
    std::vector<int32_t> best(cells, std::numeric_limits<int32_t>::max());
    std::vector<uint64_t> best_id(cells, 0);
    std::vector<int32_t> best_from(cells, 0);
    std::vector<uint8_t> at_limit(cells, 0);
    int next = 0;  // stones are numbered as they come; labels are reused past 65534
    for_owners(map_, T, [&](Owner o, const uint8_t* c, int nc, int variant, int wx, int wy) {
        const StoneBlock& blk = s.stone_block(q, o, c, nc, variant);
        for (const StoneSeed& seed : blk.seeds) {
            const uint16_t label = static_cast<uint16_t>(1 + next++ % 65534);
            if (out.id.size() <= label) {
                out.id.resize(static_cast<std::size_t>(label) + 1, 0);
                out.home_x.resize(static_cast<std::size_t>(label) + 1, 0);
                out.home_y.resize(static_cast<std::size_t>(label) + 1, 0);
            }
            out.id[label] = look_id(seed, o, c, nc, variant, floor_div(wx, T), floor_div(wy, T));
            out.home_x[label] = wx + seed.home_x - ox_;
            out.home_y[label] = wy + seed.home_y - oy_;
            if (wrap_) {
                out.home_x[label] = wrapi(out.home_x[label], w_);
                out.home_y[label] = wrapi(out.home_y[label], h_);
            }
            const Rect& d = seed.d;
            for (int y = 0; y < d.h; ++y)
                for (int x = 0; x < d.w; ++x) {
                    int cx = wx + d.x0 + x - ox_, cy = wy + d.y0 + y - oy_;
                    if (wrap_) {
                        cx = wrapi(cx, w_);
                        cy = wrapi(cy, h_);
                    } else if (cx < 0 || cy < 0 || cx >= w_ || cy >= h_) {
                        continue;
                    }
                    const std::size_t i = static_cast<std::size_t>(cy) * w_ + cx;
                    const int32_t cost = seed.cost[static_cast<std::size_t>(y) * d.w + x];
                    if (rp.reach > 0 && cost > rp.reach * 1024) continue;
                    const int32_t from = (seed.at.y - (d.y0 + y) + 4096) * 8192 + (seed.at.x - (d.x0 + x) + 4096);
                    const bool wins = cost != best[i] ? cost < best[i] : (seed.at.id != best_id[i] ? seed.at.id < best_id[i] : from < best_from[i]);
                    if (!wins) continue;
                    best[i] = cost;
                    best_id[i] = seed.at.id;
                    best_from[i] = from;
                    at_limit[i] = x == 0 || y == 0 || x == d.w - 1 || y == d.h - 1;
                    out.labels.v[i] = label;
                }
        }
    });
    for (std::size_t i = 0; i < cells; ++i) out.confined += at_limit[i];
    if (rp.joints) {
        // A cell is a joint when the cell to its right or below belongs to
        // another stone. (At the right and bottom edge of a layout that does
        // not wrap this cannot be told: there the last column and row are
        // those of a larger layout only by chance.)
        const Labels before = out.labels;
        const auto differs = [&](uint16_t mine, int x, int y) {
            if (!wrap_ && !before.inside(x, y)) return false;
            const uint16_t other = before.get(x, y);
            return other != 0 && other != mine;
        };
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) {
                const uint16_t mine = before.v[static_cast<std::size_t>(y) * w_ + x];
                if (mine != 0 && (differs(mine, x + 1, y) || differs(mine, x, y + 1))) out.labels.v[static_cast<std::size_t>(y) * w_ + x] = Labels::kWall;
            }
    }
    return out;
}

uint64_t StagedLayout::box_id(uint64_t key, int x, int y, int w, int h) {
    const StagedSource::Impl& s = *source_.impl_;
    const int T = s.g.T;
    const int wx = x + ox_, wy = y + oy_;
    // the corner nearest to the box's centre
    const int i = floor_div(2 * wx + w + T, 2 * T), j = floor_div(2 * wy + h + T, 2 * T);
    const uint8_t code = map_.code_at(i, j);
    const uint64_t where = (static_cast<uint64_t>(static_cast<uint32_t>(wx - i * T + 4096)) << 40) |
                           (static_cast<uint64_t>(static_cast<uint32_t>(wy - j * T + 4096)) << 24) | (static_cast<uint64_t>(w) << 12) |
                           static_cast<uint64_t>(h);
    return s.rng(material_, key, pack(kBoxes, kPatch, &code, 1, 0)).fork(where).next();
}

}  // namespace spritegen::tiles
