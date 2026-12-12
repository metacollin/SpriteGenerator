// Tile generator: terrain tiles with rich matching (see terrain.hpp).
#include "spritegen/tiles/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace {

int top_of(uint8_t bits) {
    int k = 0;
    while (bits >> (k + 1)) ++k;
    return k;
}

double smoothstep(double t) { return t <= 0 ? 0.0 : (t >= 1 ? 1.0 : t * t * (3 - 2 * t)); }

// A face that shows a material of its own: Ground::cut.
bool shows_cut(Face face) { return face == Face::cut || face == Face::wall || face == Face::hedge || face == Face::masonry; }

// How far (a, b) lies outside the quarter of the plane where both are
// negative, when a quarter of an ellipse with half-axes ra and rb rounds the
// quarter's corner off (negative inside; measured along the ray from the
// ellipse's centre).
double round_quarter(double a, double b, double ra, double rb) {
    if (a > -ra && b > -rb) {
        const double u = (a + ra) / ra, v = (b + rb) / rb;
        const double k = std::sqrt(u * u + v * v);
        if (k < 1e-9) return -std::min(ra, rb);
        const double reach = std::sqrt((a + ra) * (a + ra) + (b + rb) * (b + rb)) / k;  // of the ellipse, this way
        return (k - 1) * reach;
    }
    return std::max(a, b);
}

// Which corners of a tile (0 top left, 1 top right, 2 bottom left, 3 bottom
// right) ground k covers, as far as the border of k is concerned. Higher
// ground hides what lies under it, and under it the border of k runs on the
// simplest way: straight on under two hidden corners that lie side by side;
// under a single one, straight on as well if that can be, and otherwise the
// corner takes after its two neighbours.
void seen_from(const uint8_t* t, int k, bool on[4]) {
    bool hid[4];
    int hidden = 0;
    for (int i = 0; i < 4; ++i) {
        hid[i] = t[i] > k;
        on[i] = t[i] == k;
        hidden += hid[i];
    }
    if (hidden == 0) return;
    if (hidden >= 3) {
        // one corner is seen; if it is on ground k, k runs on under all the others
        bool any = false;
        for (int i = 0; i < 4; ++i) any = any || on[i];
        for (int i = 0; i < 4; ++i) on[i] = any;
        return;
    }
    bool out[4];
    for (int i = 0; i < 4; ++i) {
        out[i] = on[i];
        if (!hid[i]) continue;
        const int beside = i ^ 1, below = i ^ 2, across = i ^ 3;
        if (hid[beside]) out[i] = on[below];
        else if (hid[below]) out[i] = on[beside];
        else if (on[beside] == on[below]) out[i] = on[beside];
        else out[i] = hidden == 1 ? !on[across] : true;
    }
    for (int i = 0; i < 4; ++i) on[i] = out[i];
}

// Which way a winding border leans as it crosses the edge between two
// corners: -1, 0 or 1 times kLean pixels along the edge for every pixel
// across it. It is the difference of the two codes that says so, so that a
// map can choose (see fit_codes).
const double kLean = 0.45;

int lean_of(int ca, int cb) {
    const int d = ((ca - cb) % 3 + 3) % 3;
    return d == 0 ? 0 : (d == 1 ? 1 : -1);
}

// How a border crosses an edge between two corners: where along the edge (in
// pixels from its first corner), and how far it moves along the edge for
// every pixel it runs on across it.
struct Crossing {
    double at = 0, slant = 0;
    double wander = 0;  // how far the border strays from that line, in pixels
};

// Bumps that push a winding border about within one block of w x h pixels:
// one broad hill or hollow and smaller ones on top, in -1 to 1. There are none
// along the block's rim, so that the border passes from block to block where
// the crossings put it.
struct Bumps {
    int w = 16, h = 16;
    double broad = 0;
    double fine[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    Bumps() = default;
    Bumps(int w_, int h_, FeatureRng r) : w(w_), h(h_) {
        broad = r.range(-1.0, 1.0);
        for (auto& row : fine)
            for (double& x : row) x = r.range(-1.0, 1.0);
    }
    double node(int i, int j) const { return i < 1 || j < 1 || i > 3 || j > 3 ? 0.0 : fine[j - 1][i - 1]; }
    // at pixel (x, y) of the block
    double at(int x, int y) const {
        const double fx = (x + 0.5) * 4 / w, fy = (y + 0.5) * 4 / h;
        const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
        const double tx = smoothstep(fx - ix), ty = smoothstep(fy - iy);
        const double a = node(ix, iy), b = node(ix + 1, iy), c = node(ix, iy + 1), d = node(ix + 1, iy + 1);
        const double small = (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
        const double hx = fx < 2 ? fx / 2 : 2 - fx / 2, hy = fy < 2 ? fy / 2 : 2 - fy / 2;
        return 0.75 * broad * smoothstep(hx) * smoothstep(hy) + 0.25 * small;
    }
};

// No pixel of a mask stands alone or leaves a hole of one: `passes` times,
// over the cells for which may_change says so. at(x, y) gives the mask
// anywhere, also beyond those cells.
template <class At, class May, class Set>
void tidy(int x0, int y0, int w, int h, int passes, At at, May may_change, Set set) {
    for (int pass = 0; pass < passes; ++pass) {
        std::vector<std::pair<int, bool>> changes;
        for (int y = y0; y < y0 + h; ++y)
            for (int x = x0; x < x0 + w; ++x) {
                if (!may_change(x, y)) continue;
                int n8 = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (dx || dy) n8 += at(x + dx, y + dy);
                const int n4 = at(x - 1, y) + at(x + 1, y) + at(x, y - 1) + at(x, y + 1);
                const bool on = at(x, y);
                if (on && (n8 <= 2 || n4 <= 1)) changes.push_back({(y - y0) * w + (x - x0), false});
                if (!on && (n8 >= 6 || n4 >= 3)) changes.push_back({(y - y0) * w + (x - x0), true});
            }
        for (const auto& [cell, on] : changes) set(x0 + cell % w, y0 + cell / w, on);
    }
}

}  // namespace

// ================================================================= maps ==

TileMap::TileMap(int W_, int H_, const Staging& g, uint64_t seed) : W(W_), H(H_), codes(hashed_codes(W_, H_, false, g, seed)) {
    ground.assign(static_cast<std::size_t>(W + 1) * (H + 1), 0);
}

uint64_t TileId::key() const {
    uint64_t k = variant;
    for (int i = 0; i < 4; ++i) k = (k << 12) | (static_cast<uint64_t>(ground[i]) << 8) | code[i];
    return k;
}

TileId tile_id(const TileMap& m, int i, int j) {
    TileId id;
    for (int k = 0; k < 4; ++k) {
        id.ground[k] = m.get(i + (k & 1), j + (k >> 1));
        id.code[k] = m.codes.code_at(i + (k & 1), j + (k >> 1));
    }
    id.variant = m.codes.variant_at(i, j);
    return id;
}

void fit_codes(TileMap& m, const std::vector<Ground>& stack, const Staging& g) {
    if (g.codes < 2) return;
    const int cols = m.W + 1, rows = m.H + 1;
    // The edges whose border should lean, and which way (as lean_of counts it).
    struct Want {
        int a, b;  // the corners: indices into the codes
        int lean;
    };
    std::vector<Want> wants;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i)
            for (int vertical = 0; vertical < 2; ++vertical) {
                const int i2 = i + (vertical ? 0 : 1), j2 = j + (vertical ? 1 : 0);
                if (i2 >= cols || j2 >= rows) continue;
                const int ta = m.get(i, j), tb = m.get(i2, j2);
                const int hi = std::max(ta, tb);
                if (ta == tb || stack[static_cast<std::size_t>(hi)].straight) continue;
                // In each of the two tiles at the edge: if one of the edge's
                // corners stands alone there, the border turns around it, and
                // should lean towards it the further it runs into that tile.
                int lean = 0, straight_on = 0;
                for (int side = -1; side <= 0; ++side) {
                    const int ti = i + (vertical ? side : 0), tj = j + (vertical ? 0 : side);  // the tile
                    if (ti < 0 || tj < 0 || ti >= m.W || tj >= m.H) continue;
                    uint8_t t[4];
                    for (int c = 0; c < 4; ++c) t[c] = m.get(ti + (c & 1), tj + (c >> 1));
                    bool on[4];
                    seen_from(t, hi, on);
                    const int a = (i - ti) + 2 * (j - tj), b = (i2 - ti) + 2 * (j2 - tj);
                    const int far_a = a ^ (vertical ? 1 : 2), far_b = b ^ (vertical ? 1 : 2);
                    if (on[far_a] != on[far_b]) {  // the border runs straight on, or two borders meet
                        straight_on += on[far_a] == on[a];
                        continue;
                    }
                    const bool first_alone = on[far_a] == on[b];
                    lean += (first_alone ? 1 : -1) * (side < 0 ? 1 : -1);
                }
                const int a = static_cast<int>(m.codes.corner(i, j)), b = static_cast<int>(m.codes.corner(i2, j2));
                if (lean) wants.push_back({a, b, lean > 0 ? 1 : -1});
                else if (straight_on && stack[static_cast<std::size_t>(hi)].calm) wants.push_back({a, b, 0});
            }
    std::vector<std::vector<int>> at(m.codes.code.size());  // per corner: its wants
    for (std::size_t w = 0; w < wants.size(); ++w) {
        at[static_cast<std::size_t>(wants[w].a)].push_back(static_cast<int>(w));
        at[static_cast<std::size_t>(wants[w].b)].push_back(static_cast<int>(w));
    }
    std::vector<uint8_t>& code = m.codes.code;
    // What it costs to give corner c this code: a border that does not lean
    // into its turn counts 2, one that leans the wrong way 6, and one that
    // leans where it should run level 1. Only the wants whose other corner is
    // settled count.
    const auto cost = [&](int c, int value, const std::vector<bool>& settled) {
        int total = 0;
        for (const int w : at[static_cast<std::size_t>(c)]) {
            const Want& want = wants[static_cast<std::size_t>(w)];
            const int other = want.a == c ? want.b : want.a;
            if (!settled[static_cast<std::size_t>(other)]) continue;
            const int lean = want.a == c ? lean_of(value, code[static_cast<std::size_t>(other)]) : lean_of(code[static_cast<std::size_t>(other)], value);
            total += lean == want.lean ? 0 : (want.lean == 0 ? 1 : (lean == 0 ? 2 : 6));
        }
        return total;
    };
    // How many of the corners beside c have this code: what is drawn at two
    // such corners is alike, which shows.
    const auto alike = [&](int c, int value) {
        const int i = c % cols, j = c / cols;
        const std::size_t at_c = static_cast<std::size_t>(c);
        int n = 0;
        if (i > 0) n += code[at_c - 1] == value;
        if (i + 1 < cols) n += code[at_c + 1] == value;
        if (j > 0) n += code[at_c - static_cast<std::size_t>(cols)] == value;
        if (j + 1 < rows) n += code[at_c + static_cast<std::size_t>(cols)] == value;
        return n;
    };
    const auto choose = [&](int c, const std::vector<bool>& settled) {
        // Its own code, unless another is better: cheaper, or as cheap and
        // less like the corners beside it. The others are tried from its own
        // code on, so that which of two equally good ones it gets is as random
        // as its own code.
        const int own = code[static_cast<std::size_t>(c)];
        int best = own, least = cost(c, own, settled), same = alike(c, own);
        for (int k = 1; k < g.codes; ++k) {
            const int value = (own + k) % g.codes;
            const int t = cost(c, value, settled), a = alike(c, value);
            if (t < least || (t == least && a < same)) best = value, least = t, same = a;
        }
        const bool changed = best != code[static_cast<std::size_t>(c)];
        code[static_cast<std::size_t>(c)] = static_cast<uint8_t>(best);
        return changed;
    };
    // Along each run of such edges, from a corner that keeps its code.
    std::vector<bool> settled(code.size(), false);
    for (std::size_t first = 0; first < code.size(); ++first) {
        if (settled[first] || at[first].empty()) continue;
        std::vector<int> queue{static_cast<int>(first)};
        settled[first] = true;
        for (std::size_t q = 0; q < queue.size(); ++q)
            for (const int w : at[static_cast<std::size_t>(queue[q])]) {
                const Want& want = wants[static_cast<std::size_t>(w)];
                const int next = want.a == queue[q] ? want.b : want.a;
                if (settled[static_cast<std::size_t>(next)]) continue;
                choose(next, settled);
                settled[static_cast<std::size_t>(next)] = true;
                queue.push_back(next);
            }
    }
    // Where runs close on themselves not every want can be met: a few rounds of mending.
    for (int round = 0; round < 4; ++round) {
        bool changed = false;
        for (std::size_t c = 0; c < code.size(); ++c)
            if (!at[c].empty()) changed = choose(static_cast<int>(c), settled) || changed;
        if (!changed) break;
    }
}

// ================================================================ tiler ==

struct Tiler::Impl {
    std::vector<Ground> stack;
    Staging g;
    Scale sc;                    // lengths of the grounds are given for 32-pixel tiles
    Tint tint;
    const Style* style;          // of the tile set: every tile has it
    uint64_t seed = 1;
    StagedSource source;
    Inks inks;                   // the ramps of all grounds, one after the other
    std::vector<int> first_ramp; // per ground
    std::vector<int> face_ramp;  // per ground, if it is raised: the first ramp of the material of its face, or the ramp of its board
    int rise = 0;                // how high the highest ground stands
    SmoothOptions smooth;
    int frames = 1;              // the longest loop of a ground that moves
    std::map<uint64_t, Image> tiles;
    std::map<uint64_t, Grid> strips, interiors;

    Impl(std::vector<Ground> stack_, const Staging& g_, const Tint& tint_, uint64_t seed_)
        : stack(std::move(stack_)), g(g_), sc{g_.T}, tint(tint_), style(&style_of(tint_)), seed(seed_), source(g_, seed_) {
        // The style says how far winding borders wander (ground to walk on in
        // side view keeps its calm), up to the most that the strips have room
        // for; and how strong the rims of grounds are, and the shadows they
        // cast (still in two steps at most).
        if (!style->classic())
            for (Ground& ground : stack) {
                if (!ground.straight && !ground.calm) ground.wander = std::min(4.5, ground.wander * style->wander);
                ground.rim_lit = restep(ground.rim_lit, *style);
                ground.rim_dark = restep(ground.rim_dark, *style);
                if (ground.shadow > 0 && (style->relief >= 0.5 || ground.shadow >= 2)) ground.shadow = std::clamp(-restep(-ground.shadow, *style), 0, 2);
            }
        for (const Ground& ground : stack) {
            first_ramp.push_back(static_cast<int>(inks.ramps.size()));
            for (const Ramp& r : ground.material->inks(tint).ramps) inks.add(r);
            frames = std::max(frames, ground.material->frames);
        }
        for (std::size_t k = 0; k < stack.size(); ++k) {
            Ground& ground = stack[k];
            if (shows_cut(ground.face) && !ground.cut) ground.raised = 0;
            if (ground.raised > 0) ground.raised = sc.px(ground.raised);
            ground.raised = std::clamp(ground.raised, 0, ground.face == Face::front ? cover_max() : hang_max() + cover_max());
            rise = std::max(rise, ground.raised);
            int first = first_ramp[k] + ground.face_ramp;
            if (ground.raised && shows_cut(ground.face)) {
                first = static_cast<int>(inks.ramps.size());
                for (const Ramp& r : ground.cut->inks(tint).ramps) inks.add(r);
            }
            face_ramp.push_back(first);
        }
        // the reach of the smoothing is one more than the runs it measures
        smooth.max_run = g.smooth - 1;
        smooth.min_run = std::min(smooth.min_run, 2 * smooth.max_run + 1);
        if (g.smooth < 2) smooth.mode = Smooth::none;
    }

    // Raised ground: how many rows of a face hang below the border of its
    // ground at most, and how many of the ground's own rows it covers.
    int hang_max() const { return g.band / 2; }
    int cover_max() const { return sc.pick(2, 3, g.band - 3); }

    uint64_t layout_key(int ground) const { return salt(stack[static_cast<std::size_t>(ground)].material->name); }

    // Which design a ground shows. (Left to the seed, two grounds of one
    // material that follow each other in the stack differ.)
    uint64_t design_of(int ground) const {
        const int design = stack[static_cast<std::size_t>(ground)].design;
        return design >= 0 ? static_cast<uint64_t>(design) : (mix64(seed ^ 0x64657369676EULL) >> 8) + static_cast<uint64_t>(ground);
    }

    // ------------------------------------------------- where grounds lie --

    Crossing crossing(int ta, int tb, int ca, int cb, bool vertical) const {
        Crossing c;
        c.at = g.T / 2.0;
        const Ground& hi = stack[static_cast<std::size_t>(std::max(ta, tb))];
        if (ta == tb || hi.straight) return c;
        FeatureRng r = FeatureRng(seed, salt("tile_crossing"))
                           .fork((static_cast<uint64_t>(vertical) << 32) | (static_cast<uint64_t>(ta) << 24) | (static_cast<uint64_t>(tb) << 16) |
                                 (static_cast<uint64_t>(ca) << 8) | static_cast<uint64_t>(cb));
        c.wander = sc.d(hi.wander);
        c.slant = lean_of(ca, cb) * kLean + r.range(-0.1, 0.1);
        // the border stays clear of the two patches all the way across the strip
        const double room = ((g.T - 2 * g.band) / 2.0 - sc.d(2.5) - (g.band + 0.5) * (c.slant < 0 ? -c.slant : c.slant)) * hi.sway;
        c.at += r.range(-room, room);
        return c;
    }

    // The strip along the edge from a corner on ground ta to one on ground
    // tb: for every pixel, the grounds that lie there (bit k: ground k).
    // Cell (u, v) of a horizontal strip lies u pixels along the edge and v
    // across it; a vertical strip is the same, transposed.
    const Grid& strip(int ta, int tb, int ca, int cb, bool vertical) {
        const uint64_t key = (static_cast<uint64_t>(vertical) << 32) | (static_cast<uint64_t>(ta) << 24) | (static_cast<uint64_t>(tb) << 16) |
                             (static_cast<uint64_t>(ca) << 8) | static_cast<uint64_t>(cb);
        const auto it = strips.find(key);
        if (it != strips.end()) return it->second;
        const int b = g.band, len = g.T - 2 * b, across = 2 * b;
        const int lo = std::min(ta, tb), hi = std::max(ta, tb);
        Grid out(vertical ? across : len, vertical ? len : across, static_cast<uint8_t>(1u << lo));
        if (ta != tb) {
            const Crossing c = crossing(ta, tb, ca, cb, vertical);
            const Bumps bumps(vertical ? across : len, vertical ? len : across, FeatureRng(seed, salt("tile_strip_bumps")).fork(key));
            // second[v * len + u]: the pixel lies on the second corner's side
            std::vector<uint8_t> second(static_cast<std::size_t>(len) * across);
            for (int v = 0; v < across; ++v)
                for (int u = 0; u < len; ++u) {
                    const double x = c.at - b + c.slant * (v + 0.5 - b);  // the border, in pixels along the strip
                    // it strays less where that would bring it close to a patch
                    const double stray = std::max(0.0, std::min(c.wander, std::min(x, len - x) - sc.d(2.0)));
                    second[static_cast<std::size_t>(v) * len + u] = u + 0.5 - x + stray * (vertical ? bumps.at(v, u) : bumps.at(u, v)) >= 0;
                }
            // tidied, except for the rows that the insides of the two tiles adjoin
            tidy(
                0, 1, len, across - 2, 2,
                [&](int u, int v) -> int { return u < 0 ? 0 : (u >= len ? 1 : second[static_cast<std::size_t>(v) * len + u]); },
                [](int, int) { return true; }, [&](int u, int v, bool on) { second[static_cast<std::size_t>(v) * len + u] = on; });
            for (int v = 0; v < across; ++v)
                for (int u = 0; u < len; ++u) {
                    const bool on_hi = (second[static_cast<std::size_t>(v) * len + u] != 0) == (tb == hi);
                    if (on_hi) (vertical ? out.at(v, u) : out.at(u, v)) |= static_cast<uint8_t>(1u << hi);
                }
        }
        return strips.emplace(key, std::move(out)).first->second;
    }

    // The inside of a tile: T - 2b pixels each way.
    const Grid& interior(const TileId& id) {
        const auto it = interiors.find(id.key());
        if (it != interiors.end()) return it->second;
        const int T = g.T, b = g.band, len = T - 2 * b;
        const uint8_t* t = id.ground;
        const uint8_t* c = id.code;
        const int lowest = std::min(std::min(t[0], t[1]), std::min(t[2], t[3]));
        Grid out(len, len, static_cast<uint8_t>(1u << lowest));
        if (t[0] != t[1] || t[0] != t[2] || t[0] != t[3]) {
            // the top ground of the frame around the inside: patches and strips
            Grid frame(T, T, 0xFF);
            for (int y = 0; y < T; ++y)
                for (int x = 0; x < T; ++x) {
                    const bool mx = x >= b && x < T - b, my = y >= b && y < T - b;
                    if (mx && my) continue;
                    uint8_t bits;
                    if (!mx && !my) bits = static_cast<uint8_t>(1u << t[(x < b ? 0 : 1) + (y < b ? 0 : 2)]);
                    else if (mx) bits = y < b ? strip(t[0], t[1], c[0], c[1], false).get(x - b, y + b) : strip(t[2], t[3], c[2], c[3], false).get(x - b, y - (T - b));
                    else bits = x < b ? strip(t[0], t[2], c[0], c[2], true).get(x + b, y - b) : strip(t[1], t[3], c[1], c[3], true).get(x - (T - b), y - b);
                    frame.at(x, y) = static_cast<uint8_t>(top_of(bits));
                }
            const Crossing top = crossing(t[0], t[1], c[0], c[1], false), bottom = crossing(t[2], t[3], c[2], c[3], false);
            const Crossing left = crossing(t[0], t[2], c[0], c[2], true), right = crossing(t[1], t[3], c[1], c[3], true);
            FeatureRng r = FeatureRng(seed, salt("tile_inside")).fork(id.key());
            const Bumps bumps(len, len, r.fork(1));
            const bool joined = r.fork(2).chance(0.5);
            const double lo = b + sc.d(2.0), hi = T - b - sc.d(2.0);
            // Where a border that comes in through one edge, or through two
            // opposite edges (then one line fades into the other), lies at
            // distance d from the first of them.
            const auto line = [&](const Crossing& first, bool has_first, const Crossing& second, bool has_second, double d) {
                const double p = first.at + first.slant * d, q = second.at + second.slant * (d - T);
                const double w = has_first && has_second ? smoothstep((d - b) / len) : (has_second ? 1.0 : 0.0);
                return std::clamp(has_first || has_second ? p * (1 - w) + q * w : T / 2.0, lo, hi);
            };
            for (int k = lowest + 1; k < static_cast<int>(stack.size()); ++k) {
                if (t[0] != k && t[1] != k && t[2] != k && t[3] != k) continue;
                bool on[4];
                seen_from(t, k, on);
                const int count = on[0] + on[1] + on[2] + on[3];
                // the border of k comes in through an edge where k ends at it, in the frame as well
                const auto enters = [&](int i, int j) { return on[i] != on[j] && (t[i] >= k) != (t[j] >= k); };
                const Ground& ground = stack[static_cast<std::size_t>(k)];
                std::vector<uint8_t> mask(static_cast<std::size_t>(len) * len);
                for (int y = b; y < T - b; ++y)
                    for (int x = b; x < T - b; ++x) {
                        bool here;
                        if (ground.straight) {
                            here = on[(x < T / 2 ? 0 : 1) + (y < T / 2 ? 0 : 2)];
                        } else {
                            // The two borders cross at (bx, by) and cut the tile in
                            // four; each quarter takes after its corner. A quarter
                            // that stands alone is rounded off as widely as the
                            // frame leaves room for: its border swings from one
                            // crossing to the other.
                            const double bx = line(top, enters(0, 1), bottom, enters(2, 3), y + 0.5);
                            const double by = line(left, enters(0, 2), right, enters(1, 3), x + 0.5);
                            const double da = x + 0.5 - bx, db = y + 0.5 - by;
                            const auto quarter = [&](int q) {
                                return round_quarter((q & 1) ? -da : da, (q & 2) ? -db : db, std::min(sc.d(ground.round), (q & 1) ? T - b - bx : bx - b),
                                                     std::min(sc.d(ground.round), (q & 2) ? T - b - by : by - b));
                            };
                            double d;  // how far outside ground k the pixel lies
                            if (count == 1) d = quarter(on[0] ? 0 : (on[1] ? 1 : (on[2] ? 2 : 3)));
                            else if (count == 3) d = -quarter(!on[0] ? 0 : (!on[1] ? 1 : (!on[2] ? 2 : 3)));
                            else if (on[0] == on[1]) d = on[0] ? db : -db;
                            else if (on[0] == on[2]) d = on[0] ? da : -da;
                            else if (joined) d = -std::min(quarter(on[0] ? 1 : 0), quarter(on[0] ? 2 : 3));  // the other two stand alone
                            else d = std::min(quarter(on[0] ? 0 : 1), quarter(on[0] ? 3 : 2));
                            here = d + sc.d(ground.wander) * bumps.at(x - b, y - b) < 0;
                        }
                        mask[static_cast<std::size_t>(y - b) * len + (x - b)] = here;
                    }
                const auto inside = [&](int x, int y) { return x >= b && x < T - b && y >= b && y < T - b; };
                if (!ground.straight)
                    tidy(
                        b, b, len, len, 2,
                        [&](int x, int y) -> int { return inside(x, y) ? mask[static_cast<std::size_t>(y - b) * len + (x - b)] : frame.get(x, y) >= k; },
                        [](int, int) { return true; }, [&](int x, int y, bool v) { mask[static_cast<std::size_t>(y - b) * len + (x - b)] = v; });
                for (std::size_t i = 0; i < mask.size(); ++i)
                    if (mask[i]) out.v[i] |= static_cast<uint8_t>(1u << k);
            }
        }
        return interiors.emplace(id.key(), std::move(out)).first->second;
    }

    // The grounds that lie at every pixel of a map and its margin.
    Grid lie(const TileMap& m) {
        const int T = g.T, b = g.band;
        Grid out(m.W * T + 2 * b, m.H * T + 2 * b);
        const auto put = [&](const Grid& block, int wx, int wy) {
            for (int y = 0; y < block.h; ++y)
                for (int x = 0; x < block.w; ++x) out.v[static_cast<std::size_t>(wy + b + y) * out.w + (wx + b + x)] = block.v[static_cast<std::size_t>(y) * block.w + x];
        };
        for (int j = 0; j <= m.H; ++j)
            for (int i = 0; i <= m.W; ++i) put(Grid(2 * b, 2 * b, static_cast<uint8_t>(1u << m.get(i, j))), i * T - b, j * T - b);
        for (int j = 0; j <= m.H; ++j)
            for (int i = 0; i < m.W; ++i)
                put(strip(m.get(i, j), m.get(i + 1, j), m.codes.code_at(i, j), m.codes.code_at(i + 1, j), false), i * T + b, j * T - b);
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i <= m.W; ++i)
                put(strip(m.get(i, j), m.get(i, j + 1), m.codes.code_at(i, j), m.codes.code_at(i, j + 1), true), i * T - b, j * T + b);
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) put(interior(tile_id(m, i, j)), i * T + b, j * T + b);
        return out;
    }

    // ------------------------------------------------------- the picture --

    // What a map is drawn from: the ground of every pixel of the map and its
    // margin, and the layouts of the grounds in use.
    struct Laid {
        Grid top;
        Grid flat;                                          // with raised ground: the top ground before the blades
        std::vector<std::unique_ptr<StagedLayout>> layout;  // per ground; none for those not in use
        std::vector<std::unique_ptr<StagedLayout>> cut;     // per ground: of the material of its face, if it has one
        Grid chance;                                        // noise that the rules share
    };

    Laid lay_out(const TileMap& m) {
        const int w = m.W * g.T + 2 * g.band, h = m.H * g.T + 2 * g.band;
        const int n = static_cast<int>(stack.size());
        Grid lying = lie(m);
        Laid out;
        out.layout.resize(static_cast<std::size_t>(n));
        for (const uint8_t t : m.ground)
            if (!out.layout[t]) out.layout[t] = std::make_unique<StagedLayout>(source, layout_key(t), m.codes);
        const auto used = [&](int k) { return out.layout[static_cast<std::size_t>(k)] != nullptr; };

        // Whole pieces only. A piece lies on the ground under its home: if
        // that is the pieces' own ground, all of the piece shows, also where
        // it reaches over the border; if it is lower ground, none of it does.
        // (Under higher ground one cannot tell, and the piece is left as the
        // border cuts it.)
        for (int k = 0; k < n; ++k) {
            if (!used(k) || !stack[static_cast<std::size_t>(k)].material->pieces) continue;
            Where where;
            where.style = style;
            const Stones st = stack[static_cast<std::size_t>(k)].material->pieces(*out.layout[static_cast<std::size_t>(k)], where);
            const Grid before = lying;
            const uint8_t bit = static_cast<uint8_t>(1u << k);
            for (std::size_t i = 0; i < lying.v.size(); ++i) {
                const uint16_t piece = st.labels.v[i];
                if (!Labels::region(piece)) continue;
                const uint8_t home = before.open(st.home_x[piece], st.home_y[piece], before.v[i]);
                const int ground = top_of(home);
                if (ground == k || (ground > k && (home & bit))) {
                    lying.v[i] |= bit;
                } else if (ground < k) {
                    const uint8_t rest = static_cast<uint8_t>(before.v[i] & ~bit);
                    lying.v[i] = rest ? rest : home;
                }
            }
        }
        out.top = Grid(w, h);
        for (std::size_t i = 0; i < lying.v.size(); ++i) out.top.v[i] = static_cast<uint8_t>(top_of(lying.v[i]));
        Grid& top = out.top;

        // Blades: wherever lower ground lies above grass, single pixels of
        // grass reach one or two pixels up into it, never two side by side;
        // and here and there one hangs a pixel down over lower ground below.
        // (Raised ground ends in a face there: see relief().)
        StagedLayout shared(source, salt("tile_terrain"), m.codes);
        out.chance = shared.noise(1);
        const Grid& chance = out.chance;
        out.cut.resize(static_cast<std::size_t>(n));
        if (rise) {
            out.flat = top;
            for (int k = 0; k < n; ++k) {
                const Ground& ground = stack[static_cast<std::size_t>(k)];
                if (used(k) && ground.raised && shows_cut(ground.face))
                    out.cut[static_cast<std::size_t>(k)] = std::make_unique<StagedLayout>(source, salt(ground.cut->name), m.codes);
            }
        }
        for (int k = 0; k < n; ++k) {
            if (!used(k) || !stack[static_cast<std::size_t>(k)].teeth) continue;
            const bool high = stack[static_cast<std::size_t>(k)].raised > 0;
            const Grid before = top;
            const auto was = [&](int x, int y) -> int { return before.v[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)]; };
            for (int y = 2; y + 1 < h; ++y)
                for (int x = 0; x < w; ++x) {
                    if (was(x, y) != k) continue;
                    const uint8_t r = chance.open(x, y);
                    if (was(x, y - 1) < k && r > chance.open(x - 1, y) && r > chance.open(x + 1, y)) {
                        top.at(x, y - 1) = static_cast<uint8_t>(k);
                        if (!sc.small() && (chance.open(x, y - 1) & 1) && was(x, y - 2) < k) top.at(x, y - 2) = static_cast<uint8_t>(k);
                    }
                    if (!high && was(x, y + 1) < k && r < chance.open(x - 1, y) && r < chance.open(x + 1, y) && (r & 1)) top.at(x, y + 1) = static_cast<uint8_t>(k);
                }
        }
        return out;
    }

    // The map and its margin, in the inks of all grounds.
    Canvas paint(const TileMap& m, const Laid& laid, int frame) {
        const int w = m.W * g.T + 2 * g.band, h = m.H * g.T + 2 * g.band;
        const int n = static_cast<int>(stack.size());
        const Grid& top = laid.top;
        const Grid& chance = laid.chance;
        const auto used = [&](int k) { return laid.layout[static_cast<std::size_t>(k)] != nullptr; };
        const auto at = [&](int x, int y) -> int { return top.v[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)]; };

        // The outer step of a shadow is broken where it falls on rough
        // ground: it is kept in three of four pairs of pixels.
        const auto kept = [&](int x, int y) { return (sc.small() ? chance.open(x, y) & 3 : chance.open(x & ~1, y & ~1) & 3) != 0; };

        // Every ground is drawn over the whole map; a pixel takes the ink of
        // the ground that lies there.
        Grid air(w, h);
        bool any_air = false;
        for (std::size_t i = 0; i < air.v.size(); ++i) {
            air.v[i] = stack[top.v[i]].air;
            any_air = any_air || air.v[i];
        }
        // Side view: a pixel at the surface that sees little open air lies
        // in a crevice, in an inner corner or under an overhang, and is a
        // tone or two darker. (Of the 81 pixels around it, a pixel of a
        // level surface sees 36, and the one behind it 27.)
        std::vector<int8_t> nook;
        if (any_air) {
            nook.assign(air.v.size(), 0);
            const auto open = [&](int x, int y) { return air.v[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)] != 0; };
            // (in a smaller square for smaller tiles, and the counts with it)
            const int r = sc.pick(2, 3, 4), area = (2 * r + 1) * (2 * r + 1);
            const auto of = [&](int count) { return (count * area + 40) / 81; };
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    if (open(x, y)) continue;
                    int seen = 0, depth = 3;
                    for (int dy = -r; dy <= r; ++dy)
                        for (int dx = -r; dx <= r; ++dx) {
                            if (!open(x + dx, y + dy)) continue;
                            ++seen;
                            depth = std::min(depth, std::max(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy));
                        }
                    if (depth == 1) nook[static_cast<std::size_t>(y) * w + x] = static_cast<int8_t>(seen <= of(16) ? -2 : (seen <= of(28) ? -1 : 0));
                    else if (depth == 2) nook[static_cast<std::size_t>(y) * w + x] = static_cast<int8_t>(seen <= of(10) ? -2 : (seen <= of(20) ? -1 : 0));
                }
        }
        std::vector<Canvas> drawn(static_cast<std::size_t>(n));
        for (int k = 0; k < n; ++k) {
            if (!used(k)) continue;
            Grid cover(w, h);
            for (std::size_t i = 0; i < cover.v.size(); ++i) cover.v[i] = top.v[i] == k;
            Where where;
            where.cover = &cover;
            if (any_air) where.air = &air;
            where.frame = frame % stack[static_cast<std::size_t>(k)].material->frames;
            where.design = design_of(k);
            where.weather = stack[static_cast<std::size_t>(k)].weather;
            where.style = style;
            drawn[static_cast<std::size_t>(k)] = stack[static_cast<std::size_t>(k)].material->draw(*laid.layout[static_cast<std::size_t>(k)], where);
        }
        Canvas c(w, h, Ink{}, false);
        std::vector<std::size_t> foam;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const int k = top.v[i];
                const Ground& ground = stack[static_cast<std::size_t>(k)];
                Ink ink = drawn[static_cast<std::size_t>(k)].base_at(i);
                ink.ramp = static_cast<uint8_t>(ink.ramp + first_ramp[static_cast<std::size_t>(k)]);
                ink.kind = static_cast<uint8_t>(k * 8 + std::min<int>(ink.kind, 7));
                int tone = ground.tone;
                if (ground.water) {
                    const auto land = [&](int dx, int dy) { return !stack[static_cast<std::size_t>(at(x + dx, y + dy))].water; };
                    // How far the bank is, squared: the water is shallow
                    // along it, in two bands.
                    const int far = sc.pick(2, 3, 4);
                    int bank = 99;
                    for (int dy = -far; dy <= far; ++dy)
                        for (int dx = -far; dx <= far; ++dx)
                            if (dx * dx + dy * dy < bank && land(dx, dy)) bank = dx * dx + dy * dy;
                    if (bank <= sc.pick(2, 4, 8) && ground.shallow_ramp >= 0 && ink.ramp == first_ramp[static_cast<std::size_t>(k)])
                        ink.ramp = static_cast<uint8_t>(first_ramp[static_cast<std::size_t>(k)] + ground.shallow_ramp);
                    // The foam comes in and goes out with the wave: one row
                    // of it at the bank, broken; then two rows, the first
                    // unbroken (one, on small tiles); then hardly any, and a
                    // dark wet line.
                    const int step = water_phase(x - g.band, y - g.band, frame % kWaterFrames, g.T);
                    const bool in = step >= 2 && step <= 4, out = step >= 6;
                    const bool first = land(0, 1) || land(1, 0), second = !first && !sc.small() && (land(0, 2) || land(2, 0) || land(1, 1));
                    const int share = first ? (in ? 4 : (out ? 1 : 3)) : (second && in ? 3 : 0);  // of four pixels
                    if (land(0, -1) || land(-1, 0) || land(-1, -1)) tone -= 2;  // the bank's shadow, in two steps (one on small tiles)
                    else if (!sc.small() && (land(0, -2) || land(-2, 0) || land(-1, -2) || land(-2, -1) || land(-2, -2))) tone -= 1;
                    else if (ground.foam_ramp >= 0 && (chance.open(x, y) & 3) < share) foam.push_back(i);
                    else if (first && out) tone -= 1;
                    else if (bank <= sc.pick(4, 10, 18)) tone += 1;  // the shallows
                } else if (ground.molten) {
                    // Cooled where it meets other ground: a line of crust, of a kind of its own.
                    bool cooled = false;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) cooled = cooled || !stack[static_cast<std::size_t>(at(x + dx, y + dy))].molten;
                    if (cooled) ink = Ink{static_cast<uint8_t>(first_ramp[static_cast<std::size_t>(k)] + ground.crust_ramp), 3, static_cast<uint8_t>(k * 8 + 7)};
                } else {
                    // Wet ground beside water, scorched ground beside
                    // molten rock: a dark line at the edge and a band of two
                    // more pixels behind it, whose far side is broken.
                    int wet = 0;
                    if (ground.damp) {
                        // (smaller tiles: the band behind the line is narrower)
                        const int far = sc.pick(2, 3, 3);
                        int near = 99;
                        for (int dy = -far; dy <= far; ++dy)
                            for (int dx = -far; dx <= far; ++dx) {
                                const Ground& other = stack[static_cast<std::size_t>(at(x + dx, y + dy))];
                                if (dx * dx + dy * dy < near && (other.water || other.molten)) near = dx * dx + dy * dy;
                            }
                        wet = near <= 2 ? 2 : (near <= sc.pick(0, 4, 5) || (near <= sc.pick(4, 8, 10) && kept(x, y)) ? 1 : 0);
                    }
                    tone += wet * ground.damp;
                    const auto lower = [&](int dx, int dy) { return at(x + dx, y + dy) < k; };
                    if (wet == 2) {
                        // the wet line stands in for the rim
                    } else if (ground.rim_dark && (lower(0, 1) || lower(1, 0))) tone += ground.rim_dark;
                    else if (ground.rim_lit && (lower(0, -1) || lower(-1, 0))) tone += ground.rim_lit;
                    // the shadow of higher ground above and to the left: two steps for tall things
                    // (what stands higher than this ground casts its shadow from the foot of its face: see below)
                    const auto shade = [&](int dx, int dy) {
                        const int other = at(x + dx, y + dy);
                        return other > k && stack[static_cast<std::size_t>(other)].raised <= ground.raised ? stack[static_cast<std::size_t>(other)].shadow : 0;
                    };
                    const int beside = std::max(shade(0, -1), std::max(shade(-1, 0), shade(-1, -1)));
                    const int beyond = std::max(std::max(shade(0, -2), shade(-2, 0)), std::max(shade(-1, -2), std::max(shade(-2, -1), shade(-2, -2))));
                    if (beside) tone -= beside;
                    else if (beyond >= 2 && !sc.small() && (ground.straight || kept(x, y))) tone -= 1;  // (one step on small tiles)
                }
                if (!nook.empty()) tone += nook[i];
                ink.tone = Canvas::moved(ink.tone, tone);
                c.px[i] = ink;
            }
        // What stands on the grounds goes on top: the higher ground's over the lower's.
        for (int k = 0; k < n; ++k) {
            if (!used(k)) continue;
            const Canvas& d = drawn[static_cast<std::size_t>(k)];
            for (std::size_t i = 0; i < d.px.size(); ++i) {
                if (d.px[i].kind != kCrisp) continue;
                Ink ink = d.px[i];
                ink.ramp = static_cast<uint8_t>(ink.ramp + first_ramp[static_cast<std::size_t>(k)]);
                if (!nook.empty()) ink.tone = Canvas::moved(ink.tone, nook[i]);
                c.set_at(i, ink);
            }
        }
        // The fringe of a rug: threads on the lower ground above and below it.
        for (int k = 0; k < n; ++k) {
            const Ground& ground = stack[static_cast<std::size_t>(k)];
            if (!used(k) || ground.fringe < 0) continue;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; x += 2) {
                    if (at(x, y) >= k) continue;
                    const bool first = at(x, y - 1) == k || at(x, y + 1) == k;
                    const bool second = !first && !sc.small() && ((at(x, y - 2) == k && at(x, y - 1) < k) || (at(x, y + 2) == k && at(x, y + 1) < k));
                    if (!first && !second) continue;
                    c.set_at(static_cast<std::size_t>(y) * w + x,
                             Ink{static_cast<uint8_t>(first_ramp[static_cast<std::size_t>(k)] + ground.fringe), static_cast<uint8_t>(first ? 5 : 4), kCrisp});
                }
        }
        for (const std::size_t i : foam) {
            const int k = top.v[i];
            if (c.px[i].kind == kCrisp) continue;  // something stands in the water here
            c.set_at(i, Ink{static_cast<uint8_t>(first_ramp[static_cast<std::size_t>(k)] + stack[static_cast<std::size_t>(k)].foam_ramp), 7, kCrisp});
        }
        if (rise) relief(c, laid);
        return c;
    }

    // Raised ground: its faces, and the shadows that it casts.
    //
    // A face hangs from the border of its ground as it ran before the blades
    // were added: its lower rows over whatever lies below the border, the
    // rest over the ground's own last rows. A cut shows the pixels of its
    // material, drawn over the whole map: a tone lighter along the top,
    // darker along the foot, under a notch of the border and where the face
    // ends. Blades of the ground above hang over its top, and blades of the
    // ground below stand in front of its foot. Fronts are the ground's own
    // pixels, two tones darker under a lit edge.
    //
    // The shadow is what stands higher (ground and face) moved down and to
    // the right: by one pixel, two tones darker; by two, one tone darker;
    // and, on rough ground under what stands six pixels high or more, by
    // three. The last step is broken on rough ground. Faces and shadows are
    // exact pixels on top of the picture: they read the grounds too far
    // away to be smoothed with it.
    void relief(Canvas& c, const Laid& laid) const {
        const int w = c.w, h = c.h, n = static_cast<int>(stack.size());
        const int below = hang_max();  // how far a face hangs below the border
        const int tall = sc.px(6);     // what stands this high casts a longer shadow, and its cut is lit in two rows
        const int blades = sc.small() ? 1 : 2;  // rows of a face that blades hang over, or stand before
        const Grid& top = laid.top;
        const Grid& flat = laid.flat;
        const Grid& chance = laid.chance;
        const auto raised = [&](int ground) { return stack[static_cast<std::size_t>(ground)].raised; };
        const auto flat_at = [&](int x, int y) -> int { return flat.v[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)]; };
        // the rows of a face of this height that hang below the border
        const auto hanging = [&](int ground, int height) { return stack[static_cast<std::size_t>(ground)].face == Face::front ? 0 : std::min(height, below); };
        std::vector<Canvas> cut(static_cast<std::size_t>(n));
        for (int k = 0; k < n; ++k)
            if (laid.cut[static_cast<std::size_t>(k)]) {
                Where where;
                where.front = true;
                where.design = design_of(k);
                where.style = style;
                cut[static_cast<std::size_t>(k)] = stack[static_cast<std::size_t>(k)].cut->draw(*laid.cut[static_cast<std::size_t>(k)], where);
            }
        struct Hang {
            uint8_t ground = 0;  // whose face
            uint8_t depth = 0;   // rows from its top: 1 to height
            uint8_t height = 0;  // 0: no face here
            int8_t border = 0;   // rows down to the last row of the ground in this column (up, if negative)
        };
        std::vector<Hang> hang(static_cast<std::size_t>(w) * h);
        Grid level(w, h);  // how high what shows at a pixel stands
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const int here = flat.v[i], own = raised(here);
                level.v[i] = static_cast<uint8_t>(own);
                Hang f;
                // below the border of higher ground
                for (int d = 1; d <= below && d <= y; ++d) {
                    const int above = flat_at(x, y - d);
                    const int height = raised(above) - own;
                    if (height <= 0) continue;
                    const int under = hanging(above, height);
                    if (d <= under) f = Hang{static_cast<uint8_t>(above), static_cast<uint8_t>(height - under + d), static_cast<uint8_t>(height), static_cast<int8_t>(-d)};
                    break;
                }
                // the last rows of raised ground above its border
                for (int e = 1; !f.height && e <= cover_max() && e <= own && y + e < h; ++e) {
                    const int height = own - raised(flat_at(x, y + e));
                    if (height == 0) continue;
                    const int over = height - hanging(here, height);
                    if (e <= over) f = Hang{static_cast<uint8_t>(here), static_cast<uint8_t>(over - e + 1), static_cast<uint8_t>(height), static_cast<int8_t>(e - 1)};
                    break;
                }
                if (f.height) level.v[i] = static_cast<uint8_t>(raised(f.ground));
                hang[i] = f;
            }
        const auto hang_at = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? Hang{} : hang[static_cast<std::size_t>(y) * w + x]; };
        const auto level_at = [&](int x, int y) -> int { return level.v[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)]; };
        // a blade in column x of this row: never two side by side
        const auto blade = [&](int x, int y) {
            const uint8_t r = chance.open(x, y);
            return r > chance.open(x - 1, y) && r > chance.open(x + 1, y);
        };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const Hang f = hang[i];
                if (!f.height) {
                    // the outermost step is broken on rough ground: the second, or the third of what stands high
                    const int own = level.v[i];
                    const bool rough = !stack[top.v[i]].straight;
                    const bool whole = !rough || (chance.open(x & ~1, y & ~1) & 3) != 0;
                    int shade = 0;
                    // (on small tiles one step, and a second, broken, under what stands high)
                    if (level_at(x - 1, y - 1) > own) shade = 2;
                    else if (level_at(x - 2, y - 2) > own) shade = (sc.small() ? whole && level_at(x - 2, y - 2) >= own + tall : whole || level_at(x - 2, y - 2) >= own + tall) ? 1 : 0;
                    else if (!sc.small() && level_at(x - 3, y - 3) >= own + tall) shade = rough && whole ? 1 : 0;
                    if (!shade || stack[top.v[i]].molten) continue;
                    Ink ink = c.px[i];
                    ink.tone = Canvas::moved(ink.tone, -shade);
                    ink.kind = kCrisp;
                    c.set_at(i, ink);
                    continue;
                }
                const Ground& ground = stack[f.ground];
                const int d = f.depth, height = f.height;
                const bool ends = hang_at(x + 1, y).height == 0 && level_at(x + 1, y) < raised(f.ground);  // the face ends to the right of this pixel
                Ink ink;
                if (ground.face == Face::wall) {
                    // blades of the ground below stand before its foot
                    if (f.border < 0 && stack[top.v[i]].teeth && d > height - blades && blade(x, y + height - d + 1) && (d == height || (chance.open(x, y) & 1))) continue;
                    ink = cut[f.ground].px[i];
                    ink.ramp = static_cast<uint8_t>(ink.ramp + face_ramp[f.ground]);
                    // in the shadow of the eaves at its top, in two steps; dark where it stands on the ground, and where it ends
                    const int tone = d == 1 ? -3 : (d == 2 ? -2 : (d == 3 || d == height || ends ? -1 : 0));
                    ink.tone = Canvas::moved(ink.tone, tone);
                } else if (ground.face == Face::cut) {
                    // blades: of the ground above over the first rows (they are its own pixels), of the ground below before the last
                    if (f.border >= 0 && ground.teeth && d <= blades && blade(x, y - d + 1) && (d == 1 || (chance.open(x, y) & 1))) continue;
                    if (f.border < 0 && stack[top.v[i]].teeth && d > height - blades && blade(x, y + height - d + 1) && (d == height || (chance.open(x, y) & 1))) continue;
                    // the border above this column, and how it runs in the columns beside it
                    const int edge = y + f.border;
                    const auto up = [&](int dx, int dy) { return raised(flat_at(x + dx, edge + dy)) >= raised(f.ground); };
                    const bool notch = (up(-1, 1) && up(1, 1)) || (up(-1, 1) && up(-1, 2)) || (up(1, 1) && up(1, 2));
                    ink = cut[f.ground].px[i];
                    ink.ramp = static_cast<uint8_t>(ink.ramp + face_ramp[f.ground]);
                    // in bands: lit along the top, darker towards the foot
                    int tone = 0;
                    if (d == 1) tone = 2;
                    else if (d == 2 && height >= tall) tone = 1;
                    else if (d == height) tone = -3;
                    else if (d == height - 1 && height >= sc.px(4)) tone = -2;
                    else if (2 * d > height + 1) tone = -1;
                    // gullies: under a notch of the border, and here and there; lit on their right
                    const auto gully = [&](int cx) {
                        const uint8_t r = chance.open(cx, edge);
                        return (r & 3) == 0 && r > chance.open(cx - 2, edge) && r > chance.open(cx + 2, edge);
                    };
                    if (d > 1 && (notch || ends || gully(x))) tone -= 1;
                    else if (d > 1 && d < height - 1 && gully(x - 1)) tone += 1;
                    ink.tone = Canvas::moved(ink.tone, tone);
                } else if (ground.face == Face::hedge) {
                    // Its top ends in leaves: in steps two pixels wide, the
                    // face begins one to three rows down, and what is above
                    // it there is still the top (the same leaves, in light).
                    // (on small tiles, steps of a pixel, and the face begins one or two rows down)
                    const int skip = sc.small() ? chance.open(x, y + f.border) & 1 : std::min<int>(chance.open(x & ~1, y + f.border) & 3, 2);
                    if (f.border >= 0 && d <= skip) continue;
                    // blades of the ground below stand before its foot
                    if (f.border < 0 && stack[top.v[i]].teeth && d > height - blades && blade(x, y + height - d + 1) && (d == height || (chance.open(x, y) & 1))) continue;
                    ink = cut[f.ground].px[i];
                    ink.ramp = static_cast<uint8_t>(ink.ramp + face_ramp[f.ground]);
                    // in bands: a line of shade under the leaves of the top, darker toward the ground, darkest where it stands on it and where it ends
                    int tone = 0;
                    if (d == height) tone = -2;
                    else if (2 * d > height + 1 || d == skip + 1) tone = -1;
                    if (ends && d < height) tone -= 1;
                    ink.tone = Canvas::moved(ink.tone, tone);
                } else if (ground.face == Face::masonry) {
                    ink = cut[f.ground].px[i];
                    ink.ramp = static_cast<uint8_t>(ink.ramp + face_ramp[f.ground]);
                    // without colour: what lies behind the face shows
                    if ((inks.colour(ink) >> 24) == 0) continue;
                    // blades of the ground below stand before its foot
                    if (f.border < 0 && stack[top.v[i]].teeth && d > height - blades && blade(x, y + height - d + 1) && (d == height || (chance.open(x, y) & 1))) continue;
                    // dark where it stands on the ground, and where it ends
                    int tone = d == height ? -1 : 0;
                    if (ends && d < height) tone -= 1;
                    ink.tone = Canvas::moved(ink.tone, tone);
                } else if (ground.face == Face::front) {
                    ink = c.px[i];
                    ink.tone = Canvas::moved(ink.tone, d == 1 ? 1 : (d == height ? -3 : -2));
                } else {
                    const int step = g.T / 2;  // boards a half tile long
                    const bool joint = ((x % step) + step) % step == sc.px(5);
                    ink = Ink{static_cast<uint8_t>(face_ramp[f.ground]), static_cast<uint8_t>(joint ? 1 : (d == height ? 2 : 3)), kCrisp};
                }
                ink.kind = kCrisp;
                c.set_at(i, ink);
            }
    }

    Image cropped(const Image& img, int x0, int y0, int w, int h) const {
        Image out;
        out.resize(w, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) out.set(x, y, img.get(x0 + x, y0 + y));
        return out;
    }

    Image picture(const TileMap& m, int frame) {
        const Laid laid = lay_out(m);
        return cropped(spritegen::tiles::render(paint(m, laid, frame), inks, smooth), g.band, g.band, m.W * g.T, m.H * g.T);
    }

    // The frame of the loop that `frame` stands for, for a tile with these grounds at its corners: 0 if none of them moves.
    int frame_of(const TileId& id, int frame) const {
        int loop = 1;
        for (const uint8_t t : id.ground) loop = std::max(loop, stack[t].material->frames);
        return ((frame % loop) + loop) % loop;
    }
};

Tiler::Tiler(std::vector<Ground> stack, const Staging& g, const Tint& tint, uint64_t seed) : impl_(new Impl(std::move(stack), g, tint, seed)) {}

Tiler::~Tiler() = default;

const Staging& Tiler::staging() const { return impl_->g; }

int Tiler::frames() const { return impl_->frames; }

std::size_t Tiler::tiles_made() const { return impl_->tiles.size(); }

const Image& Tiler::tile(const TileId& id, int frame) {
    frame = impl_->frame_of(id, frame);
    const uint64_t key = id.key() * 64 + static_cast<uint64_t>(frame);
    const auto it = impl_->tiles.find(key);
    if (it != impl_->tiles.end()) return it->second;
    // a map of this one tile
    TileMap m;
    m.W = m.H = 1;
    m.ground.assign(id.ground, id.ground + 4);
    m.codes = CodeMap(1, 1, false);
    m.codes.code.assign(id.code, id.code + 4);
    m.codes.variant = {id.variant};
    return impl_->tiles.emplace(key, impl_->picture(m, frame)).first->second;
}

Image Tiler::assemble(const TileMap& m, int frame) {
    const int T = impl_->g.T;
    Image img;
    img.resize(m.W * T, m.H * T);
    for (int j = 0; j < m.H; ++j)
        for (int i = 0; i < m.W; ++i) blit(img, tile(tile_id(m, i, j), frame), i * T, j * T);
    return img;
}

Image Tiler::render(const TileMap& m, int frame) { return impl_->picture(m, ((frame % impl_->frames) + impl_->frames) % impl_->frames); }

Grid Tiler::grounds(const TileMap& m) {
    const Grid all = impl_->lay_out(m).top;
    const int b = impl_->g.band;
    Grid out(m.W * impl_->g.T, m.H * impl_->g.T);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) out.v[static_cast<std::size_t>(y) * out.w + x] = all.v[static_cast<std::size_t>(y + b) * all.w + x + b];
    return out;
}

// ============================================================ the stack ==

std::vector<Ground> top_grounds() {
    std::vector<Ground> s(7);
    // deep water is the same water, a tone darker: the ripples run on from one into the other
    for (int k = 0; k < 2; ++k) {
        s[static_cast<std::size_t>(k)].material = find_material("water");
        s[static_cast<std::size_t>(k)].water = true;
        s[static_cast<std::size_t>(k)].foam_ramp = 2;
        s[static_cast<std::size_t>(k)].shallow_ramp = 3;
    }
    s[0].tone = -1;
    s[0].label = "deep water";
    s[1].wander = 3.0;
    s[2].material = find_material("sand");
    s[2].wander = 3.0;
    s[2].rim_dark = -1;
    s[2].damp = -1;
    s[3].material = find_material("dirt");
    s[3].wander = 3.2;
    s[3].rim_dark = -1;
    s[3].damp = -1;
    s[4].material = find_material("grass");
    s[4].wander = 3.6;
    s[4].teeth = true;
    s[4].rim_lit = -1;
    s[4].rim_dark = -2;
    s[4].shadow = 1;
    s[5].material = find_material("cobble");
    s[5].straight = true;
    s[6].material = find_material("planks");
    s[6].straight = true;
    s[6].rim_dark = -2;
    s[6].shadow = 2;
    return s;
}

std::vector<Ground> weathered(std::vector<Ground> stack, int level) {
    for (Ground& g : stack) {
        if (!g.material) continue;
        const std::string_view name = g.material->name;
        static const char* const kBuilt[] = {"cobble", "planks", "brick",  "wall", "mosaic", "glazed", "shingles", "ashlar", "concrete",
                                             "tread",  "grating", "tin",   "iron", "copper", "hull",   "deck"};
        for (const char* built : kBuilt)
            if (name == built) g.weather = std::clamp(level, 0, 2);
    }
    return stack;
}

std::vector<Ground> raised_grounds() {
    std::vector<Ground> s = top_grounds();
    s[5].raised = 5;  // the cobbles: a terrace
    s[5].face = Face::front;
    s[6].raised = 4;  // the planks: a deck
    s[6].face = Face::board;
    s[6].face_ramp = 0;
    Ground plateau = s[4];
    plateau.label = "plateau";
    plateau.raised = 9;
    plateau.face = Face::cut;
    plateau.cut = find_material("deep");
    plateau.rim_lit = -1;
    s.push_back(plateau);
    return s;
}

std::vector<Ground> village_grounds() {
    std::vector<Ground> s(8);
    s[0].material = find_material("water");
    s[0].water = true;
    s[0].foam_ramp = 2;
    s[0].shallow_ramp = 3;
    s[1].material = find_material("dirt");
    s[1].wander = 3.2;
    s[1].rim_dark = -1;
    s[1].damp = -1;
    s[2].material = find_material("grass");
    s[2].wander = 3.6;
    s[2].teeth = true;
    s[2].rim_lit = -1;
    s[2].rim_dark = -2;
    s[2].shadow = 1;
    s[3].material = find_material("cobble");
    s[3].straight = true;
    s[4].material = find_material("planks");
    s[4].straight = true;
    s[4].rim_dark = -2;
    s[4].shadow = 2;
    for (int k = 5; k <= 6; ++k) {
        Ground& rug = s[static_cast<std::size_t>(k)];
        rug.material = find_material("carpet");
        rug.label = k == 5 ? "rug" : "second rug";
        rug.straight = true;
        rug.rim_dark = -1;
        rug.shadow = 1;
        rug.fringe = 2;  // undyed wool
    }
    s[7].material = find_material("thatch");
    s[7].label = "roof";
    s[7].straight = true;
    s[7].raised = 9;
    s[7].face = Face::wall;
    s[7].cut = find_material("planks");
    return s;
}

std::vector<Ground> badlands_grounds() {
    std::vector<Ground> s(5);
    s[0].material = find_material("lava");
    s[0].molten = true;
    s[0].crust_ramp = 0;
    s[1].material = find_material("dirt");
    s[1].wander = 3.2;
    s[1].rim_dark = -1;
    s[1].damp = -1;
    s[2].material = find_material("cracked");
    s[2].wander = 3.4;
    s[2].damp = -1;
    s[3].material = find_material("cobble");
    s[3].straight = true;
    s[4] = s[1];
    s[4].label = "mesa";
    s[4].tone = 1;
    s[4].raised = 9;
    s[4].face = Face::cut;
    s[4].cut = find_material("deep");
    return s;
}

std::vector<Ground> woods_grounds() {
    std::vector<Ground> s(6);
    s[0].material = find_material("water");
    s[0].water = true;
    s[0].foam_ramp = 2;
    s[0].shallow_ramp = 3;
    s[0].wander = 3.0;
    s[1].material = find_material("dirt");
    s[1].wander = 3.2;
    s[1].rim_dark = -1;
    s[1].damp = -1;
    s[2].material = find_material("forest");
    s[2].wander = 3.8;
    s[2].damp = -1;
    s[3].material = find_material("grass");
    s[3].wander = 3.6;
    s[3].teeth = true;
    s[3].rim_lit = -1;
    s[3].rim_dark = -2;
    s[3].shadow = 1;
    s[4].material = find_material("cobble");
    s[4].straight = true;
    s[5].material = find_material("hedge");
    s[5].straight = true;
    s[5].raised = 9;
    s[5].face = Face::hedge;
    s[5].cut = find_material("hedge");
    return s;
}

std::vector<Ground> town_grounds() {
    std::vector<Ground> s(8);
    s[0].material = find_material("water");
    s[0].water = true;
    s[0].foam_ramp = 2;
    s[0].shallow_ramp = 3;
    s[0].wander = 3.0;
    s[1].material = find_material("dirt");
    s[1].wander = 3.2;
    s[1].rim_dark = -1;
    s[1].damp = -1;
    s[2].material = find_material("grass");
    s[2].wander = 3.6;
    s[2].teeth = true;
    s[2].rim_lit = -1;
    s[2].rim_dark = -2;
    s[2].shadow = 1;
    s[3].material = find_material("cobble");
    s[3].straight = true;
    s[4].material = find_material("mosaic");
    s[4].straight = true;
    s[4].rim_dark = -1;
    s[5].material = find_material("glazed");
    s[5].straight = true;
    s[5].rim_dark = -1;
    s[6].material = find_material("ashlar");
    s[6].label = "rampart";
    s[6].design = 1;
    s[6].straight = true;
    s[6].raised = 9;
    s[6].face = Face::masonry;
    s[6].cut = find_material("ashlar");
    s[7].material = find_material("shingles");
    s[7].label = "roof";
    s[7].straight = true;
    s[7].raised = 9;
    s[7].face = Face::wall;
    s[7].cut = find_material("framed");
    return s;
}

std::vector<Ground> winter_grounds() {
    std::vector<Ground> s(6);
    s[0].material = find_material("water");
    s[0].water = true;
    s[0].foam_ramp = 2;
    s[0].shallow_ramp = 3;
    s[0].wander = 3.0;
    s[1].material = find_material("ice");
    s[1].wander = 3.0;
    s[1].rim_lit = 1;
    s[1].rim_dark = -1;
    s[2].material = find_material("dirt");
    s[2].wander = 3.2;
    s[2].rim_dark = -1;
    s[2].damp = -1;
    s[3].material = find_material("grass");
    s[3].wander = 3.6;
    s[3].teeth = true;
    s[3].rim_lit = -1;
    s[3].rim_dark = -2;
    s[3].shadow = 1;
    s[4].material = find_material("snow");
    s[4].wander = 3.4;
    s[4].rim_lit = 1;
    s[4].rim_dark = -1;
    s[4].shadow = 1;
    s[5].material = find_material("cobble");
    s[5].straight = true;
    return s;
}

std::vector<Ground> works_grounds() {
    std::vector<Ground> s(8);
    s[0].material = find_material("water");
    s[0].water = true;
    s[0].foam_ramp = 2;
    s[0].shallow_ramp = 3;
    s[0].straight = true;  // a canal
    s[1].material = find_material("dirt");
    s[1].wander = 3.2;
    s[1].rim_dark = -1;
    s[1].damp = -1;
    s[2].material = find_material("concrete");
    s[2].straight = true;
    s[3].material = find_material("tread");
    s[3].straight = true;
    s[3].rim_dark = -1;
    s[4].material = find_material("grating");
    s[4].straight = true;
    s[5].material = find_material("iron");
    s[5].straight = true;
    s[5].rim_dark = -1;
    s[6].material = find_material("tin");
    s[6].label = "shed";
    s[6].straight = true;
    s[6].raised = 9;
    s[6].face = Face::wall;
    s[6].cut = find_material("concrete");
    s[7].material = find_material("copper");
    s[7].label = "hall";
    s[7].straight = true;
    s[7].raised = 9;
    s[7].face = Face::wall;
    s[7].cut = find_material("iron");
    return s;
}

std::vector<Ground> station_grounds() {
    std::vector<Ground> s(5);
    s[0].material = find_material("grating");
    s[0].straight = true;
    s[1].material = find_material("hull");
    s[1].design = 0;
    s[1].straight = true;
    s[2].material = find_material("deck");
    s[2].straight = true;
    s[2].rim_dark = -1;
    s[3].material = find_material("tread");
    s[3].straight = true;
    s[3].rim_dark = -1;
    s[4].material = find_material("hull");
    s[4].label = "bulkhead";
    s[4].design = 1;
    s[4].straight = true;
    s[4].rim_lit = 1;
    s[4].rim_dark = -2;
    s[4].raised = 9;
    s[4].face = Face::masonry;
    s[4].cut = find_material("hull");
    return s;
}

const char* name_of(const Ground& ground) { return ground.label ? ground.label : ground.material->name; }

std::vector<Ground> side_grounds() {
    std::vector<Ground> s(5);
    s[0].material = find_material("air");
    s[0].air = true;
    // ground to walk on: its top runs level, close to the middle of the tiles
    s[1].material = find_material("soil");
    s[1].wander = 1.6;
    s[1].sway = 0.4;
    s[1].round = 7.0;
    s[1].calm = true;
    s[2].material = find_material("deep");
    s[2].wander = 3.0;
    s[3].material = find_material("rock");
    s[3].wander = 2.0;
    s[4].material = find_material("brick");
    s[4].straight = true;
    return s;
}

std::vector<Ground> wall_grounds() {
    std::vector<Ground> s(3);
    s[0].material = find_material("air");
    s[0].air = true;
    s[1].material = find_material("wall");
    s[1].straight = true;
    s[2].material = find_material("cavern");
    s[2].wander = 2.0;
    return s;
}

std::vector<Ground> platform_grounds() {
    std::vector<Ground> s(2);
    s[0].material = find_material("air");
    s[0].air = true;
    s[1].material = find_material("platform");
    s[1].straight = true;
    return s;
}

}  // namespace spritegen::tiles
