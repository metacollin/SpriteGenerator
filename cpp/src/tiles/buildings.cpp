// Tile generator: buildings, each designed whole from its footprint (see
// buildings.hpp).
#include "spritegen/tiles/buildings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles {

bool Building::operator==(const Building& o) const {
    return kind == o.kind && x == o.x && y == o.y && w == o.w && h == o.h && storeys == o.storeys && wall == o.wall && roof == o.roof && shape == o.shape &&
           paint == o.paint && smoke == o.smoke && seed == o.seed;
}

namespace {

const std::vector<BuildingKind> kKinds = {
    {"house", 3, 4, 12, 10, "a house of one or two storeys, its door in the middle of its front"},
};

const std::vector<BuildingChoice> kChoices = {
    {"storeys", {"1", "2"}},
    {"wall", {"timber", "stone", "brick", "boards"}},
    {"roof", {"shakes", "slate", "pantiles", "thatch"}},
    {"shape", {"gable", "hip", "facing"}},
    {"paint", {"green", "blue", "red", "ochre"}},
    {"smoke", {"no", "yes"}},
};

}  // namespace

const std::vector<BuildingKind>& building_kinds() { return kKinds; }

const BuildingKind* find_building_kind(std::string_view name) {
    for (const BuildingKind& k : kKinds)
        if (name == k.name) return &k;
    return nullptr;
}

const std::vector<BuildingChoice>& building_choices() { return kChoices; }

int* building_choice(Building& b, std::string_view key) {
    if (key == "storeys") return &b.storeys;
    if (key == "wall") return &b.wall;
    if (key == "roof") return &b.roof;
    if (key == "shape") return &b.shape;
    if (key == "paint") return &b.paint;
    if (key == "smoke") return &b.smoke;
    return nullptr;
}

int building_choice(const Building& b, std::string_view key) {
    Building copy = b;
    const int* v = building_choice(copy, key);
    return v ? *v : -1;
}

namespace {

// A storey is this many pixels of front; the ground floor has the plinth.
const int kGroundFloor = 64, kUpperFloor = 54;
int front_height(int storeys) { return storeys == 2 ? kGroundFloor + kUpperFloor : kGroundFloor; }

}  // namespace

bool check_building(const Building& b, int W, int H, std::string& error) {
    const BuildingKind* k = find_building_kind(b.kind);
    if (!k) {
        std::string known;
        for (const BuildingKind& e : kKinds) known += (known.empty() ? "" : ", ") + std::string(e.name);
        error = "no kind of building called '" + b.kind + "' (there are: " + known + ")";
        return false;
    }
    const std::string name = "a " + b.kind + " at " + std::to_string(b.x) + ", " + std::to_string(b.y);
    if (b.w < k->min_w || b.h < k->min_h || b.w > k->max_w || b.h > k->max_h) {
        error = name + " is " + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles; a " + b.kind + " is " + std::to_string(k->min_w) + " to " +
                std::to_string(k->max_w) + " tiles wide and " + std::to_string(k->min_h) + " to " + std::to_string(k->max_h) + " high";
        return false;
    }
    if (b.x < 0 || b.y < 0 || b.x + b.w > W || b.y + b.h > H) {
        error = name + " (" + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles) does not lie inside the map of " + std::to_string(W) + " x " +
                std::to_string(H) + " tiles";
        return false;
    }
    for (const BuildingChoice& c : kChoices) {
        const int v = building_choice(b, c.key);
        if (v < -1 || v >= static_cast<int>(c.values.size())) {
            error = name + ": its " + c.key + " is " + std::to_string(v) + ", which is not one of the choices";
            return false;
        }
    }
    if (b.storeys == 1 && 32 * b.h - front_height(2) < 40) {
        error = name + " is " + std::to_string(b.h) + " tiles high: a house of two storeys needs 5 at least";
        return false;
    }
    return true;
}

Building settled(const Building& b, uint64_t map_seed) {
    Building s = b;
    if (s.seed == 0) s.seed = mix64(map_seed ^ mix64(salt("building") + static_cast<uint64_t>(b.x) * 0x10001ull + static_cast<uint64_t>(b.y) * 0x1000193ull)) | 1;
    FeatureRng rng(s.seed, salt("house_choices"));
    const int H = 32 * s.h;
    if (s.storeys < 0) {
        const bool roomy = H - front_height(2) >= 40;
        const double two = !roomy ? 0.0 : (s.h >= 6 ? 0.55 : 0.2);
        s.storeys = rng.chance(two) ? 1 : 0;
    } else {
        rng.next();
    }
    const double pick_shape = rng.uniform();
    if (s.shape < 0) s.shape = pick_shape < 0.4 ? 0 : (pick_shape < 0.7 ? 1 : 2);
    const int wall = static_cast<int>(rng.below(4));
    if (s.wall < 0) s.wall = wall;
    const double pick_roof = rng.uniform();
    if (s.roof < 0) s.roof = pick_roof < 0.3 ? 0 : (pick_roof < 0.55 ? 1 : (pick_roof < 0.85 ? 2 : 3));
    const int paint = static_cast<int>(rng.below(4));
    if (s.paint < 0) s.paint = paint;
    const bool smoke = rng.chance(0.65);
    if (s.smoke < 0) s.smoke = smoke ? 1 : 0;
    return s;
}

namespace {

// =============================================================== inks ==

enum : uint8_t {
    kAir, kShade, kShade2,                            // nothing; shadow on the ground, strong and light
    kPlaster, kBeam, kGlass, kLamp, kWattle,          // the framed wall; a window lit from within
    kStone, kStonePale, kStoneWarm, kJoint,           // stone
    kMortar, kBrick, kBrickOrange, kBrickBurnt,       // brick
    kBoard, kBoardPale,                               // boards
    kShake, kShakeDark, kSlate, kSlateDark, kClay, kClayDark, kThatch, kThatchDark,
    kIron, kGreen, kBlue, kRed, kOchre, kLeaf, kBloom, kMoss, kSmoke, kSmokeThin, kSnow, kSnowShade, kIce,
};

Ramp with_alpha(Ramp r, uint32_t a) {
    for (uint32_t& c : r) c = (c & 0x00FFFFFFu) | (a << 24);
    return r;
}

// The inks of houses: those of the grounds they are made of (the framed wall,
// dressed stone, brick, planks, shingles, thatch), so that a house is the
// colour of the street it stands in, and a few of their own.
Inks house_inks(const Tint& t) {
    const Inks fr = framed_inks(t), as = ashlar_inks(t), br = brick_inks(t), pl = planks_inks(t), sh = shingles_inks(t), th = thatch_inks(t);
    Inks k;
    k.add(Ramp{});
    const Ramp shade = ramp_of(t, Stuff::gloom, world_of(t) == 0 ? 0.22 : 0.20, 0.040, world_of(t) == 0 ? 270 : 255, 0.5);
    k.add(with_alpha(shade, 120));
    k.add(with_alpha(shade, 60));
    k.add(fr.ramps[0]);
    k.add(fr.ramps[1]);
    k.add(fr.ramps[2]);
    k.add(ramp_of(t, Stuff::glow, 0.760, 0.120, 78));
    k.add(ramp_of(t, Stuff::wood, 0.460, 0.060, 55, 0.9));
    k.add(as.ramps[1]);
    k.add(as.ramps[2]);
    k.add(as.ramps[3]);
    k.add(as.ramps[0]);
    k.add(br.ramps[0]);
    k.add(br.ramps[1]);
    k.add(br.ramps[2]);
    k.add(br.ramps[3]);
    k.add(pl.ramps[1]);
    k.add(pl.ramps[2]);
    k.add(sh.ramps[1]);
    k.add(sh.ramps[0]);
    k.add(sh.ramps[5]);
    k.add(sh.ramps[4]);
    k.add(sh.ramps[10]);
    k.add(sh.ramps[9]);
    k.add(th.ramps[0]);
    k.add(th.ramps[3]);
    k.add(ramp_of(t, Stuff::metal, 0.340, 0.012, 250, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.500, 0.090, 150, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.500, 0.080, 245, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.500, 0.120, 25, 0.9));
    k.add(ramp_of(t, Stuff::dye, 0.660, 0.100, 80, 0.9));
    k.add(ramp_of(t, Stuff::leaf, 0.550, 0.120, 135));
    k.add(ramp_of(t, Stuff::bloom, 0.620, 0.170, 22));
    k.add(moss_ramp(t));
    const Ramp smoke = ramp_of(t, Stuff::white, 0.860, 0.012, 250, 0.6);
    k.add(with_alpha(smoke, 200));
    k.add(with_alpha(smoke, 130));
    const Inks sn = snow_inks(t), ic = ice_inks(t);
    k.add(sn.ramps[0]);
    k.add(sn.ramps[1]);
    k.add(ic.ramps[0]);
    return k;
}

// ============================================================ picture ==

// A building's canvas: its rectangle, with the reach around it. Coordinates
// are those of the rectangle: (0, 0) is its top left pixel.
struct Pic {
    Canvas c;
    int M;
    Pic(int W, int H, int margin) : c(W + 2 * margin, H + 2 * margin, Ink{kAir, 0, 0}, false), M(margin) {}
    bool in(int x, int y) const { return x + M >= 0 && y + M >= 0 && x + M < c.w && y + M < c.h; }
    std::size_t at(int x, int y) const { return static_cast<std::size_t>(y + M) * c.w + static_cast<std::size_t>(x + M); }
    void put(int x, int y, uint8_t ramp, int tone) {
        if (in(x, y)) c.px[at(x, y)] = Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), 1};
    }
    Ink get(int x, int y) const { return in(x, y) ? c.px[at(x, y)] : Ink{kAir, 0, 0}; }
    bool solid(int x, int y) const { return get(x, y).ramp > kShade2; }
    void shade(int x, int y, int d) {
        if (!in(x, y)) return;
        Ink& i = c.px[at(x, y)];
        if (i.ramp > kShade2) i.tone = Canvas::moved(i.tone, d);
    }
    void rect(int x0, int y0, int x1, int y1, uint8_t ramp, int tone) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) put(x, y, ramp, tone);
    }
};

uint64_t hash3(uint64_t seed, int64_t a, int64_t b) { return mix64(seed ^ mix64(static_cast<uint64_t>(a) * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(b))); }
int floor_mod(int a, int b) { return ((a % b) + b) % b; }

// A row of n cells run by an elementary rule for `steps` steps from a start
// that is its own mirror image (the low bits of `bits`, mirrored), with
// nothing beyond either end. A rule that treats its left and right neighbour
// alike keeps the row a mirror image.
std::vector<uint8_t> symmetric_row(int n, int rule, int steps, uint64_t bits) {
    std::vector<uint8_t> a(static_cast<std::size_t>(std::max(n, 0)), 0);
    for (int i = 0; i < (n + 1) / 2; ++i)
        if ((bits >> i) & 1) a[static_cast<std::size_t>(i)] = a[static_cast<std::size_t>(n - 1 - i)] = 1;
    for (int s = 0; s < steps; ++s) {
        std::vector<uint8_t> b(a.size());
        for (int i = 0; i < n; ++i) {
            const int l = i > 0 ? a[static_cast<std::size_t>(i - 1)] : 0, c = a[static_cast<std::size_t>(i)];
            const int r = i + 1 < n ? a[static_cast<std::size_t>(i + 1)] : 0;
            b[static_cast<std::size_t>(i)] = static_cast<uint8_t>((rule >> (l * 4 + c * 2 + r)) & 1);
        }
        a = b;
    }
    return a;
}

// Every pixel of a line from (x0, y0) to (x1, y1) once.
template <class F>
void line(int x0, int y0, int x1, int y1, F f) {
    const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        f(x0, y0);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) err += dy, x0 += sx;
        if (e2 <= dx) err += dx, y0 += sy;
    }
}

// =========================================================== geometry ==

// Where the parts of a house lie, in the pixels of its rectangle.
struct Geo {
    int W = 0, H = 0;
    int ov = 4;          // the roof reaches this far beyond the walls on either side
    int R = 0;           // the roof's height on screen: the front starts here
    int eave = 0;        // a roof along the front covers rows [0, eave)
    int ridge_top = 0, ridge_bot = 0;
    int x0 = 0, x1 = 0;  // the walls
    int shape = 0;       // 0 gable along the front, 1 hipped, 2 gable facing the front
    int xi = 0;          // hipped: how far the ridge stops short of either end
    int ya = 0, Gh = 0, D = 0;  // a gable facing the front: its apex, its height, how far back its ridge runs on screen
    double fall = 0;     // ... and how steeply its barge boards fall: pixels down per pixel out
    // how far column x is from the middle of the house (the two middle columns: 0)
    int d(int x) const { return x < W / 2 ? W / 2 - 1 - x : x - W / 2; }
    // the lower edge of a roof whose gable faces the front
    int barge(int x) const { return ya + static_cast<int>(std::lround(d(x) * fall)); }
    // the first row of the front (its wall, or its gable) in column x
    int front_top(int x) const { return shape == 2 ? barge(x) + 2 : R; }
    // hipped: in row y the hip at the left end reaches to this column (exclusive)
    int hip(int y) const {
        if (shape != 1) return 0;
        if (y < ridge_top) return xi * y / std::max(1, ridge_top);
        if (y < ridge_bot) return xi;
        if (y < eave) return xi * (eave - 1 - y) / std::max(1, eave - 1 - ridge_bot);
        return 0;
    }
};

Geo geometry(const Building& s) {
    Geo g;
    g.W = 32 * s.w;
    g.H = 32 * s.h;
    g.shape = s.shape;
    g.R = g.H - front_height(s.storeys + 1);
    g.eave = g.R + 2;
    g.ridge_top = std::clamp(g.R / 8, 5, 9);
    g.ridge_bot = g.ridge_top + 5;
    g.x0 = g.ov;
    g.x1 = g.W - g.ov;
    if (s.shape == 1) g.xi = std::max(4, std::min((g.eave - g.ridge_bot) * 3 / 4, g.W / 2 - 16));
    if (s.shape == 2) {
        g.Gh = std::max(8, std::min((g.W / 2 - g.ov) * 4 / 5, g.R - 16));
        g.ya = g.R - g.Gh;
        g.D = g.ya;
        g.fall = static_cast<double>(g.Gh) / (g.W / 2 - 1 - g.x0);
    }
    return g;
}

// ============================================================ roofing ==

// The slopes of a roof.
enum Surface { kNearSlope = 0, kFarSlope = 1, kLeftHip = 3, kRightHip = 4, kLeftSlope = 5, kRightSlope = 6 };

// The tone of a pixel of roofing from where it lies on its slope: v how far
// up from the eave, u along it. Courses run along the eave. In each the butt,
// toward the eave, catches the light, and the course above throws a shadow
// on its top.
struct Roofing {
    int roof = 0;
    uint64_t seed = 0;
    int ch = 7, sw = 9;  // course height, shingle width
    Grid patch;          // shingles of another age, in patches: a majority rule over the shingles
    explicit Roofing(const Building& b) : roof(b.roof), seed(b.seed) {
        ch = roof == 0 ? 7 : (roof == 1 ? 6 : (roof == 2 ? 8 : 9));
        sw = roof == 0 ? 9 : (roof == 1 ? 10 : 8);
        patch = life_like(random_grid(64, 64, 0.42, FeatureRng(seed, salt("roof_patches"))), life_rule("B5678/S45678"), 6);
    }
    struct Spot {
        int course, shingle, rr, lu;
    };
    Spot where(int surf, int u, int v) const {
        const int course = v / ch, rr = ch - 1 - v % ch;  // rr: 0 just under the course above, ch - 1 the butt
        const int off = static_cast<int>(hash3(seed, course, surf) % static_cast<uint64_t>(sw)) + (course % 2) * (sw / 2);
        const int uu = u + off;
        const int shingle = floor_div(uu, sw);
        return {course, shingle, rr, uu - shingle * sw};
    }
    int tone(int surf, int u, int v) const {
        const Spot s = where(surf, u, v);
        const uint64_t r = hash3(seed, s.course * 1000 + surf, s.shingle);
        const int older = patch.get(s.shingle + 23 * surf, s.course) ? -1 : 0;
        const int shift = ((r & 7) == 0 ? -1 : ((r & 7) == 1 ? 1 : 0)) + older;
        if (roof == 3) {
            // thatch: straws down the slope in dashes of five, staggered from
            // one column to the next, and soft lines where the courses are tied
            const int stagger = static_cast<int>(hash3(seed, u, 7 + surf) % 5);
            const uint64_t q = hash3(seed, u, (v + stagger) / 5 + surf * 100);
            if (s.rr == 0) return (q & 1) ? 3 : 4;
            return ((q & 3) == 0 ? 4 : ((q & 3) == 1 ? 6 : 5)) + older;
        }
        if (roof == 2) {
            // pantiles: a crest and a trough across each tile
            static const int across[8] = {4, 5, 6, 7, 6, 5, 4, 3};
            int t = across[floor_mod(s.lu + 8 * s.shingle, 8)] + older;
            if (s.rr == 0) t = std::min(t, 2);
            else if (s.rr == 1) t -= 1;
            else if (s.rr == ch - 1) t += 1;
            return t;
        }
        if (s.rr == 0) return 2;
        if (s.rr == 1) return 3;
        if (s.lu == 0) return 2;
        if (s.lu == 1) return 6 + std::min(0, shift);
        if (s.rr == ch - 1) return 6 + shift;
        int t = 5 + shift;
        if (roof == 0 && s.lu >= 2 && (hash3(seed, u, s.course) % 7) == 0) t -= 1;  // the grain of the shakes
        return t;
    }
    // A shingle that has come away, on an old roof: the batten shows in the dark under it.
    bool missing(int surf, int u, int v) const {
        if (roof >= 2) return false;
        const Spot s = where(surf, u, v);
        return hash3(seed ^ 0x5151, s.course * 1000 + surf, s.shingle) % 61 == 0 && s.rr >= 1 && s.rr < ch - 1;
    }
};

// ============================================================== front ==

struct Opening {
    int cx;           // its middle
    int top, bottom;  // rows [top, bottom)
    int half;         // half the width of its frame
    bool door = false, shutters = false, box = false, lit = false;
};

void timber_member(Pic& p, int x0, int y0, int x1, int y1, bool upright) {
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            int tone = 4;
            if (upright) tone = x == x0 ? 5 : (x == x1 - 1 ? 2 : 4);
            else tone = y == y0 ? 5 : (y == y1 - 1 ? 2 : 4);
            p.put(x, y, kBeam, tone);
        }
}

void window(Pic& p, const Opening& o, const Building& s, uint64_t id) {
    const int x0 = o.cx - o.half, x1 = o.cx + o.half;  // the frame: [x0, x1)
    const uint8_t frame = s.wall == 1 ? kStonePale : kBeam;
    const uint8_t paint = static_cast<uint8_t>(kGreen + s.paint);
    if (o.shutters)
        for (int side = 0; side < 2; ++side) {
            const int a = side == 0 ? x0 - 7 : x1;
            for (int y = o.top; y < o.bottom; ++y)
                for (int x = a; x < a + 7; ++x) {
                    const int u = x - a, v = y - o.top, span = o.bottom - o.top;
                    int tone = u == 0 ? 6 : (u == 3 || u == 6 ? 3 : 5);
                    if (y == o.top) tone = 6;
                    if (y == o.bottom - 1) tone = 3;
                    if (u > 0 && u < 6 && (v == 3 || v == span - 4)) tone = 6;  // the battens
                    p.put(x, y, paint, tone);
                }
        }
    for (int y = o.top; y < o.bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            if (x == x0 || x == x1 - 1 || y == o.top || y == o.bottom - 1) {
                p.put(x, y, frame, (x == x0 || y == o.top) ? 6 : 3);
                continue;
            }
            if (x == x0 + 1 || x == x1 - 2 || y == o.top + 1 || y == o.bottom - 2) {
                p.put(x, y, frame, (x == x0 + 1 || y == o.top + 1) ? 5 : 4);
                continue;
            }
            const int gx = x - (x0 + 2), gy = y - (o.top + 2), gw = x1 - x0 - 4, gh = o.bottom - o.top - 4;
            if (gx == gw / 2 || gy == gh / 2) {
                p.put(x, y, frame, o.lit ? 3 : 6);  // the bars
                continue;
            }
            if (o.lit) {
                // lit from within: brightest in the lower panes, where the lamp is
                p.put(x, y, kLamp, gy < 2 ? 5 : (gy < gh / 2 ? 6 : 7));
                continue;
            }
            int tone = 2;
            if (gy < 2) tone = 1;                                   // in the shade of the head
            else if (gx < gw / 2 && gy < gh / 2) tone = 3;          // the upper left pane catches the sky
            if (gx > 0 && gx < gw / 2 && gy >= 2 && gy < gh / 2 && (gx + gy) % 7 == 3) tone = 6;  // a streak of light
            if ((id & 3) == 0 && gx >= gw / 2 + 1 && gy >= 2 && gx - gw / 2 - 1 < (gh - gy) / 3) tone = 0;  // a curtain
            p.put(x, y, kGlass, tone);
        }
    for (int x = x0 - 2; x < x1 + 2; ++x) {  // the sill
        p.put(x, o.bottom, frame, 7);
        p.put(x, o.bottom + 1, frame, 4);
        p.shade(x, o.bottom + 2, -1);
    }
    if (o.box)
        for (int x = x0; x < x1; ++x) {
            p.put(x, o.bottom - 3, paint, 5);
            p.put(x, o.bottom - 2, paint, 4);
            p.put(x, o.bottom - 1, paint, 3);
            const uint64_t r = hash3(id, x, 1);
            const int high = 2 + static_cast<int>(r % 3);
            for (int k = 1; k <= high; ++k) p.put(x, o.bottom - 3 - k, kLeaf, k == high ? 6 : (k == 1 ? 3 : 4 + static_cast<int>((r >> 4) & 1)));
            if ((r >> 8) % 3 == 0) p.put(x, o.bottom - 3 - high, kBloom, (r >> 12) & 1 ? 7 : 5);
        }
}

void door(Pic& p, const Opening& o, const Building& s, int H) {
    const int x0 = o.cx - o.half, x1 = o.cx + o.half;  // the frame, outside
    const uint8_t frame = s.wall == 1 ? kStonePale : kBeam;
    const uint8_t leaf = s.wall == 2 || s.wall == 3 ? static_cast<uint8_t>(kGreen + s.paint) : static_cast<uint8_t>(kBoard);
    const int span = o.bottom - o.top;
    for (int y = o.top; y < o.bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            const int u = x - x0, v = y - o.top;
            if (u < 3 || u >= x1 - x0 - 3 || v < 4) {
                int tone = u == 0 || v == 0 ? 6 : ((u == x1 - x0 - 1 || (v == 3 && u >= 3 && u < x1 - x0 - 3)) ? 2 : 4);
                if (u == 1 && v > 0) tone = 5;
                p.put(x, y, frame, tone);
                continue;
            }
            const int lu = u - 3, lw = x1 - x0 - 6;
            int tone = lu % 6 == 5 ? 2 : (lu % 6 == 0 ? 5 : 4);  // planks
            if (v < 6) tone -= 2;  // the shade under the head
            else if (v < 8) tone -= 1;
            if (lu < 2) tone -= 1;  // and beside the post on the left
            if ((v == 12 || v == span - 12) && lu < lw * 2 / 3) p.put(x, y, kIron, lu == lw * 2 / 3 - 1 ? 5 : 3);  // the hinges
            else if ((v == 13 || v == span - 11) && lu < lw * 2 / 3) p.put(x, y, leaf, tone - 2);
            else p.put(x, y, leaf, tone);
            if (lu == lw - 4 && (v == span / 2 || v == span / 2 + 1)) p.put(x, y, kIron, v == span / 2 ? 6 : 2);  // the latch
        }
    for (int x = x0 - 2; x < x1 + 2; ++x) {  // a step of stone before the door, on the ground
        p.put(x, H, kStonePale, 7);
        p.put(x, H + 1, kStonePale, 5);
        p.put(x, H + 2, kStonePale, 4);
        p.put(x, H + 3, kStonePale, 2);
    }
}

// ============================================================== smoke ==

// The cyclic automaton of the smoke, settled into waves: every cell moves on
// at every step, so that the picture is the same again after kSmokeFrames.
const Grid& smoke_waves() {
    static const Grid settled = [] {
        const int kSide = 12;
        const auto lively = [](const Grid& g) {
            const Grid next = cyclic(g, kSmokeFrames, 1, true, 1);
            for (std::size_t i = 0; i < g.v.size(); ++i)
                if (next.v[i] != (g.v[i] + 1) % kSmokeFrames) return false;
            return true;
        };
        for (uint64_t attempt = 0; attempt < 64; ++attempt) {
            const Grid g = cyclic(random_states(kSide, 8, kSmokeFrames, FeatureRng(attempt, salt("smoke_waves"))), kSmokeFrames, 1, true, 400);
            if (lively(g)) return g;
        }
        Grid plain(kSide, 8);  // waves in step all the way across: not reached in practice
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < kSide; ++x) plain.at(x, y) = static_cast<uint8_t>((x + y) % kSmokeFrames);
        return plain;
    }();
    return settled;
}

// Smoke rising from a flue at (fx, fy): a plume that widens and leans with
// the wind. Its puffs are the waves of the settled automaton, two pixels to a
// cell, carried up two pixels a frame: the waves repeat every 16 pixels up,
// so the loop closes after kSmokeFrames. The puffs are lit on the side of the
// light and shaded on the other, and thin out as they rise.
void smoke(Pic& p, int fx, int fy, int frame) {
    const Grid& waves = smoke_waves();
    const int kHigh = 46, kLeft = 12, kWide = 44;
    std::vector<int8_t> state(static_cast<std::size_t>(kWide) * (kHigh + 2), -1);  // -1: no smoke
    const auto cell = [&](int x, int y) -> int {
        const int i = x - (fx - kLeft), j = fy - y;
        if (i < 0 || i >= kWide || j < 0 || j > kHigh + 1) return -1;
        return state[static_cast<std::size_t>(j) * kWide + static_cast<std::size_t>(i)];
    };
    for (int h = 1; h <= kHigh; ++h) {
        const int y = fy - h, lean = h / 3, half = 2 + h / 5;
        for (int dx = -half; dx <= half; ++dx) {
            const int x = fx + lean + dx;
            const int st = waves.get(floor_div(x - fx, 2), floor_div(y + 2 * frame, 2));
            const int edge = half - std::abs(dx);
            if (st >= 6 || (edge <= 1 && st >= 4)) continue;   // the gaps between the puffs, and their ragged sides
            if (h > kHigh - 14 && (st >= 3 || edge <= 1)) continue;  // thinner at the top
            const int i = x - (fx - kLeft);
            if (i >= 0 && i < kWide) state[static_cast<std::size_t>(h) * kWide + static_cast<std::size_t>(i)] = static_cast<int8_t>(st);
        }
    }
    // Shreds of fewer than three pixels' company blow away, and small holes
    // close (a dark dot in a puff would look back like an eye): first the
    // pixels of a hole that have five of their neighbours in the smoke, then
    // those that have seven.
    for (int pass = 0; pass < 2; ++pass) {
        const std::vector<int8_t> before = state;
        const auto was = [&](int i, int j) {
            return i >= 0 && i < kWide && j >= 0 && j <= kHigh + 1 && before[static_cast<std::size_t>(j) * kWide + static_cast<std::size_t>(i)] >= 0;
        };
        for (int j = 1; j <= kHigh; ++j)
            for (int i = 0; i < kWide; ++i) {
                int company = 0;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di) company += (di || dj) && was(i + di, j + dj);
                const std::size_t at = static_cast<std::size_t>(j) * kWide + static_cast<std::size_t>(i);
                if (pass == 0 && before[at] >= 0 && company < 3) state[at] = -1;
                if (before[at] < 0 && company >= (pass == 0 ? 5 : 7)) state[at] = 5;
            }
    }
    for (int h = 1; h <= kHigh; ++h)
        for (int i = 0; i < kWide; ++i) {
            const int x = fx - kLeft + i, y = fy - h;
            const int st = cell(x, y);
            if (st < 0) continue;
            const bool lit = cell(x - 1, y) < 0 || cell(x, y - 1) < 0;
            const bool dark = cell(x + 1, y) < 0 || cell(x, y + 1) < 0;
            int tone = lit && !dark ? 7 : (dark && !lit ? 4 : (st <= 2 ? 6 : 5));
            if (h > kHigh * 2 / 3) tone -= 1;  // thinning out
            p.put(x, y, h > kHigh / 2 ? kSmokeThin : kSmoke, tone);
        }
}

// ============================================================== house ==

// The front of a house, laid out before anything is drawn: its places for
// windows, an odd number, the door in the middle one; one to a tile (in the
// middles of the tiles of a front that is an odd number of tiles wide, on
// their borders for an even number), none too near the ends. Which of them
// have windows, on either floor, are rows of a rule that keeps a row its own
// mirror image.
struct Plan {
    std::vector<int> slot;
    int rule = 90;
    std::vector<Opening> open;  // the door first
};

Plan plan_front(const Building& s, const Geo& g, FeatureRng& rng, bool dusk) {
    Plan plan;
    const int W = g.W, H = g.H, R = g.R;
    for (int k = 0; k <= s.w; ++k) {
        const int cx = s.w % 2 ? 16 + 32 * k : 32 * k;
        if (cx - 16 >= g.x0 + 2 && cx + 16 <= g.x1 - 2) plan.slot.push_back(cx);
    }
    const std::vector<int>& slot = plan.slot;
    const int n = static_cast<int>(slot.size());
    const int mid = n / 2;
    plan.rule = rng.chance(0.5) ? 90 : 150;
    const int steps1 = 1 + rng.below(4);
    const int steps2 = 2 + rng.below(4);
    const uint64_t bits1 = rng.next();
    const uint64_t bits2 = rng.next();
    std::vector<uint8_t> row = symmetric_row(n, plan.rule, steps1, bits1);
    const std::vector<uint8_t> row2 = symmetric_row(n, plan.rule, steps2, bits2);
    int windows = 0;
    for (int i = 0; i < n; ++i) windows += i != mid && row[static_cast<std::size_t>(i)];
    if (windows == 0) std::fill(row.begin(), row.end(), 1);
    const bool shutters = s.wall != 1 && rng.chance(0.6);
    const bool boxes = rng.chance(0.5);
    const uint64_t lamp_bits = rng.next();
    const std::vector<uint8_t> lamps = symmetric_row(n, 150, 2, lamp_bits);
    // the ground floor, the upper one, a window in a gable that faces the front
    plan.open.push_back({slot[static_cast<std::size_t>(mid)], H - 48, H, 14, true});
    for (int i = 0; i < n; ++i)
        if (i != mid && row[static_cast<std::size_t>(i)])
            plan.open.push_back({slot[static_cast<std::size_t>(i)], H - 46, H - 22, 9, false, shutters, boxes, dusk && (lamps[static_cast<std::size_t>(i)] || i % 2 == 1)});
    if (s.storeys == 1)
        for (int i = 0; i < n; ++i)
            if (row2[static_cast<std::size_t>(i)] || i == mid)
                plan.open.push_back({slot[static_cast<std::size_t>(i)], H - 100, H - 78, 9, false, shutters, boxes && i != mid, dusk && !lamps[static_cast<std::size_t>(i)]});
    if (s.shape == 2 && g.Gh >= 34) plan.open.push_back({W / 2, R - 26, R - 8, 7, false, false, false, dusk});
    return plan;
}

void draw_house(Pic& p, const Building& s, const Tint& tint, int weather, int frame) {
    const Geo g = geometry(s);
    const int W = g.W, H = g.H, R = g.R, x0 = g.x0, x1 = g.x1;
    FeatureRng rng(s.seed, salt("house"));
    // the grids of the majority rules lie over the rectangle (the chimney's
    // top, above it, reads them around the torus)
    TorusLayout L(W, H, s.seed);
    const auto layout_at = [&](const Grid& grid, int x, int y) { return grid.get(x, y); };
    const bool dusk = std::string_view(biome_of(tint).name) == "twilight";
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";

    const Plan plan = plan_front(s, g, rng, dusk);
    const std::vector<int>& slot = plan.slot;
    const int n = static_cast<int>(slot.size());
    const int rule = plan.rule;
    const int plinth = 8;
    const int top_y = s.shape == 2 ? g.ya : R;  // the highest row of the front
    const auto in_front = [&](int x, int y) { return x >= x0 && x < x1 && y >= g.front_top(x) && y < H - plinth; };

    // ---- the wall
    const Grid masses = L.blobs(1, life_rule("B4678/S35678"), 0.42, 30);
    if (s.wall == 0) {
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x)
                if (in_front(x, y)) p.put(x, y, kPlaster, layout_at(masses, x, y) ? 5 : 6);
    } else if (s.wall == 1) {
        // courses of stone, from the foot up
        int y = H - plinth, course = 0;
        while (y > top_y) {
            const int ch = 7 + static_cast<int>(hash3(s.seed, course, 99) % 3);
            const int top = std::max(top_y, y - ch);
            int x = x0 - static_cast<int>(hash3(s.seed, course, 7) % 10), stone = 0;
            while (x < x1) {
                const uint64_t r = hash3(s.seed, course, stone++);
                const int sw = 10 + static_cast<int>(r % 11);
                const uint8_t ramp = (r >> 8) % 7 == 0 ? kStonePale : ((r >> 8) % 7 == 1 ? kStoneWarm : kStone);
                const int shift = static_cast<int>((r >> 16) % 3) - 1;
                for (int yy = top; yy < y; ++yy)
                    for (int xx = std::max(x, x0); xx < std::min(x + sw, x1); ++xx) {
                        if (!in_front(xx, yy)) continue;
                        if (yy == y - 1 || xx == x + sw - 1) {
                            p.put(xx, yy, kJoint, 3);
                            continue;
                        }
                        int tone = 5 + shift - (layout_at(masses, xx, yy) ? 1 : 0);
                        if (yy == top || !in_front(xx, yy - 1)) tone += 1;
                        else if (yy == y - 2) tone -= 1;
                        if (xx == x) tone += 1;
                        else if (xx == x + sw - 2) tone -= 1;
                        p.put(xx, yy, ramp, tone);
                    }
                x += sw;
            }
            y = top;
            ++course;
        }
        // quoins at the corners
        int qy = H - plinth, q = 0;
        while (qy > R) {
            const int top = std::max(R, qy - 8);
            const int qw = q % 2 ? 9 : 15;
            for (int side = 0; side < 2; ++side)
                for (int yy = top; yy < qy; ++yy)
                    for (int k = 0; k < qw; ++k) {
                        const int xx = side == 0 ? x0 + k : x1 - 1 - k;
                        if (!in_front(xx, yy)) continue;
                        if (yy == qy - 1 || k == qw - 1) {
                            p.put(xx, yy, kJoint, 3);
                            continue;
                        }
                        int tone = yy == top ? 7 : (yy == qy - 2 ? 5 : 6);
                        if (k == 0) tone = side == 0 ? 7 : 4;
                        p.put(xx, yy, kStonePale, tone);
                    }
            qy = top;
            ++q;
        }
    } else if (s.wall == 2) {
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (!in_front(x, y)) continue;
                const int v = H - plinth - 1 - y;  // rows up from the plinth
                const int course = v / 4, lv = v % 4;
                const int u = x - x0 + (course % 2) * 5;
                const int brick = u / 10, lu = u % 10;
                if (lv == 3 || lu == 9) {
                    p.put(x, y, kMortar, 5);
                    continue;
                }
                const uint64_t r = hash3(s.seed, course, brick);
                const uint8_t ramp = r % 9 == 0 ? kBrickBurnt : (r % 9 == 1 ? kBrickOrange : kBrick);
                const int tone = (lv == 2 ? 6 : (lv == 0 ? 4 : 5)) + ((r >> 8) % 3 == 0 ? -1 : 0) - (layout_at(masses, x, y) ? 1 : 0);
                p.put(x, y, ramp, tone);
            }
    } else {
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (!in_front(x, y)) continue;
                if (y < R) {
                    // the gable: upright boards with battens
                    const int lu = floor_mod(x - W / 2, 7);
                    p.put(x, y, kBoard, lu == 0 ? 6 : (lu == 6 ? 3 : 5));
                    continue;
                }
                const int v = (H - plinth - 1 - y) % 6;  // from the foot of each board
                const int tone = v == 5 ? 6 : (v == 0 ? 2 : (v == 1 ? 4 : 5));
                const uint64_t r = hash3(s.seed, (H - plinth - 1 - y) / 6, x / 40);
                p.put(x, y, (r & 3) == 0 ? kBoardPale : kBoard, tone - (layout_at(masses, x, y) && v > 1 ? 1 : 0));
            }
        for (int side = 0; side < 2; ++side)
            for (int y = R; y < H - plinth; ++y)
                for (int k = 0; k < 4; ++k) p.put(side == 0 ? x0 + k : x1 - 4 + k, y, kBoardPale, k == 0 ? 6 : (k == 3 ? 3 : 5));
    }
    {  // the plinth: a course of stones
        int x = x0, stone = 0;
        while (x < x1) {
            const uint64_t r = hash3(s.seed, 777, stone++);
            const int sw = 9 + static_cast<int>(r % 9);
            for (int y = H - plinth; y < H; ++y)
                for (int xx = x; xx < std::min(x + sw, x1); ++xx) {
                    if (xx == x + sw - 1 || y == H - plinth) {
                        p.put(xx, y, kJoint, y == H - plinth ? 2 : 3);
                        continue;
                    }
                    int tone = y == H - plinth + 1 ? 6 : (y == H - 1 ? 3 : 5);
                    if (xx == x) tone += 1;
                    p.put(xx, y, kStone, tone - static_cast<int>((r >> 8) % 2));
                }
            x += sw;
        }
    }

    const std::vector<Opening>& open = plan.open;

    // ---- the frame of a framed house: posts, rails, braces
    if (s.wall == 0) {
        const int sill_beam = H - plinth - 4;
        std::vector<int> posts = {x0, x1 - 4};
        for (int i = 0; i + 1 < n; ++i) posts.push_back((slot[static_cast<std::size_t>(i)] + slot[static_cast<std::size_t>(i + 1)]) / 2 - 1);
        if (n > 0) {
            posts.push_back(slot.front() - 17);
            posts.push_back(slot.back() + 15);
        }
        std::sort(posts.begin(), posts.end());
        posts.erase(std::unique(posts.begin(), posts.end()), posts.end());
        posts.erase(std::remove_if(posts.begin(), posts.end(), [&](int x) { return x < x0 || x > x1 - 4 || (x > x0 && x < x0 + 6) || (x < x1 - 4 && x > x1 - 10); }),
                    posts.end());
        struct Storey {
            int top, bottom, lintel, sill;
        };
        std::vector<Storey> st;
        if (s.storeys == 0) st.push_back({R + 4, sill_beam, H - 49, H - 22});
        else {
            st.push_back({H - kGroundFloor, sill_beam, H - 49, H - 22});
            st.push_back({R + 4, H - kGroundFloor - 5, H - 103, H - 78});
        }
        const auto brace = [&](int ax, int ay, int bx, int by) {
            const int len = std::max(std::abs(bx - ax), std::abs(by - ay));
            for (int k = 0; k <= len; ++k) {
                const int x = ax + (len ? (bx - ax) * k / len : 0), y = ay + (len ? (by - ay) * k / len : 0);
                for (int t = 0; t < 3; ++t)
                    if (in_front(x + t, y)) p.put(x + t, y, kBeam, t == 0 ? 5 : (t == 2 ? 2 : 4));
            }
        };
        // which way the braces lean in each panel: two rows of the window's
        // rule, so that they are mirrored about the door as the windows are
        const int panels = static_cast<int>(posts.size()) - 1;
        const uint64_t brace_bits = rng.next();
        const std::vector<uint8_t> lean_a = symmetric_row(std::max(panels, 1), rule, 1, brace_bits);
        const std::vector<uint8_t> lean_b = symmetric_row(std::max(panels, 1), rule, 2, brace_bits >> 8);
        for (const Storey& f : st) {
            for (int k = 0; k < panels; ++k) {
                const int a = posts[static_cast<std::size_t>(k)] + (posts[static_cast<std::size_t>(k)] == x0 ? 4 : 3), b = posts[static_cast<std::size_t>(k) + 1];
                bool has = false;
                for (const Opening& o : open) has = has || (o.cx >= a && o.cx < b && o.top < f.bottom && o.bottom > f.top);
                if (has) continue;
                const int code = lean_a[static_cast<std::size_t>(k)] * 2 + lean_b[static_cast<std::size_t>(k)];
                const bool left = (a + b) / 2 < W / 2;
                // 0: leaning out from the middle; 1: toward it; 2: a cross; 3: as 0
                const bool down_right = code == 1 ? !left : left;
                if (code == 2 || down_right) brace(a, f.top + 4, b - 3, f.bottom - 1);
                if (code == 2 || !down_right) brace(b - 3, f.top + 4, a, f.bottom - 1);
            }
            for (const int ry : {f.lintel, f.sill}) timber_member(p, x0, ry, x1, ry + 3, false);
            timber_member(p, x0, f.top, x1, f.top + 4, false);
        }
        if (s.storeys == 1) {
            timber_member(p, x0, H - kGroundFloor - 5, x1, H - kGroundFloor, false);
            for (int x = x0 + 5; x < x1 - 5; x += 8) p.rect(x, H - kGroundFloor - 3, x + 3, H - kGroundFloor - 1, kBeam, 2);  // the ends of the joists
        }
        timber_member(p, x0, sill_beam, x1, sill_beam + 4, false);
        for (const int x : posts) timber_member(p, x, R + 4, x + (x == x0 || x == x1 - 4 ? 4 : 3), sill_beam, true);
        if (s.shape == 2) {
            // the gable: a tie beam, a king post, and two struts out to the barge boards
            timber_member(p, x0, R, x1, R + 4, false);
            timber_member(p, W / 2 - 2, g.ya, W / 2 + 1, R, true);
            const int q = (W / 2 - x0) / 2;
            brace(W / 2 - 3 - q, g.barge(W / 2 - 1 - q) + 2, W / 2 - 4, R - 1);
            brace(W / 2 + q, g.barge(W / 2 + q) + 2, W / 2 + 1, R - 1);
        }
        // The plaster lies a little behind the timber, in its shade below it
        // and to its right. On an old house some has fallen away from the wattle.
        const Grid fallen = weather >= 2 ? L.blobs(2, life_rule("B4678/S35678"), 0.40, 30) : Grid(1, 1);
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (p.get(x, y).ramp != kPlaster) continue;
                if (weather >= 2 && layout_at(fallen, x, y)) {
                    const bool rim = p.get(x, y - 1).ramp != kWattle && p.get(x, y - 1).ramp == kPlaster;
                    p.put(x, y, kWattle, rim ? 2 : ((x + 2 * y) % 5 < 2 ? 3 : 5));
                    continue;
                }
                if (p.get(x, y - 1).ramp == kBeam || p.get(x - 1, y).ramp == kBeam) p.shade(x, y, -1);
            }
    }
    for (const Opening& o : open) {
        if (o.door) door(p, o, s, H);
        else window(p, o, s, hash3(s.seed, o.cx, o.top));
    }
    // ---- the roof
    const uint8_t r_main = s.roof == 0 ? kShake : (s.roof == 1 ? kSlate : (s.roof == 2 ? kClay : kThatch));
    const uint8_t r_dark = s.roof == 0 ? kShakeDark : (s.roof == 1 ? kSlateDark : (s.roof == 2 ? kClayDark : kThatchDark));
    const uint8_t board = s.roof == 3 ? r_dark : static_cast<uint8_t>(kBeam);
    const Roofing roofing(s);
    // which slope each pixel of the roof lies on, and where on it: for the moss
    Grid slope(W + 2 * p.M, H + 2 * p.M, 0);
    // Snow lies on the roofs in a hard winter, but for patches that the wind
    // has swept bare; the lines of the courses show through it faintly.
    const Grid swept = snowy ? L.blobs(5, life_rule("B4678/S35678"), 0.42, 30) : Grid(1, 1);
    const Grid swept2 = snowy ? L.blobs(6, life_rule("B4678/S35678"), 0.42, 30) : Grid(1, 1);
    const Grid drifts = snowy ? L.blobs(7, life_rule("B4678/S35678"), 0.45, 30) : Grid(1, 1);
    const auto shingle = [&](int x, int y, int surf, int u, int v, int light) {
        if (snowy && !(layout_at(swept, x, y) && layout_at(swept2, x, y))) {
            const Roofing::Spot sp = roofing.where(surf, u, v);
            int tone = 6 + std::max(light, -1) - (layout_at(drifts, x, y) ? 1 : 0);
            if (sp.rr == 0) tone -= 1;  // the courses show through
            if (hash3(s.seed ^ 0x77, x, y) % 41 == 0) tone = 8;  // a glint
            p.put(x, y, light < 0 ? kSnowShade : kSnow, tone);
            return;
        }
        if (weather >= 2 && roofing.missing(surf, u, v)) {
            const Roofing::Spot sp = roofing.where(surf, u, v);
            p.put(x, y, r_dark, sp.rr == roofing.ch / 2 ? 4 : 2);
            return;
        }
        p.put(x, y, r_main, roofing.tone(surf, u, v) + light);
        slope.at(x + p.M, y + p.M) = static_cast<uint8_t>(1 + surf);
    };
    if (s.shape != 2) {
        for (int y = 0; y < g.eave; ++y)
            for (int x = 0; x < W; ++x) {
                const int hl = g.hip(y);
                if (x < hl) shingle(x, y, kLeftHip, y, x, 1);                       // in the light
                else if (W - 1 - x < hl) shingle(x, y, kRightHip, y, W - 1 - x, -1);  // in shade
                else if (y < g.ridge_top) shingle(x, y, kFarSlope, x, y, 1);         // it faces the sky
                else if (y >= g.ridge_bot) shingle(x, y, kNearSlope, x, g.eave - 1 - y, 0);
                else {
                    const int rr = y - g.ridge_top;
                    if (snowy && !(layout_at(swept, x, y) && layout_at(swept2, x, y))) {
                        static const int snow[5] = {8, 8, 7, 6, 4};
                        p.put(x, y, rr == 4 ? kSnowShade : kSnow, snow[rr]);
                    } else if (s.roof == 2) {
                        static const int across[8] = {5, 6, 7, 7, 6, 5, 4, 2};
                        p.put(x, y, r_main, across[(x + 3) % 8] - (rr == 4 ? 3 : 0) + (rr == 0 ? 1 : 0));
                    } else if (s.roof == 3) {
                        // a roll of straw along the ridge, held by rods laid crosswise
                        static const int roll[5] = {6, 6, 5, 5, 2};
                        const bool rod = rr >= 1 && rr <= 3 && (floor_mod(x + rr, 6) == 0 || floor_mod(x - rr, 6) == 0);
                        p.put(x, y, rr == 4 ? r_dark : r_main, rod ? 7 : roll[rr]);
                    } else {
                        static const int down[5] = {7, 6, 5, 4, 2};
                        p.put(x, y, r_main, down[rr]);
                    }
                }
            }
        if (s.shape == 1)
            for (int side = 0; side < 2; ++side) {
                const auto mx = [&](int x) { return side == 0 ? x : W - 1 - x; };
                // the edges of the hips: a lit cap, and its shade on the slope beside it
                line(0, 0, g.xi, g.ridge_top, [&](int x, int y) { p.put(mx(x), y, r_main, side == 0 ? 7 : 5), p.put(mx(x), y + 1, r_main, side == 0 ? 6 : 2); });
                line(g.xi, g.ridge_bot - 1, 0, g.eave - 1, [&](int x, int y) { p.put(mx(x), y, r_main, side == 0 ? 7 : 6), p.put(mx(x + 1), y, r_main, side == 0 ? 3 : 2); });
            }
        if (s.shape == 0)
            for (int y = 0; y < g.eave; ++y) {
                p.put(0, y, board, 6);
                p.put(1, y, board, 5);
                p.put(2, y, board, 3);
                p.put(W - 3, y, board, 5);
                p.put(W - 2, y, board, 4);
                p.put(W - 1, y, board, 2);
            }
        if (s.roof == 3 && !snowy)
            for (int x = g.xi; x < W - g.xi; ++x) {
                // the edge of the ridge roll is cut in points, one every eight pixels
                const int depth = 3 - std::abs(floor_mod(x, 8) - 4) + 1;
                for (int k = 0; k < depth; ++k) p.put(x, g.ridge_bot + k, k + 1 == depth ? r_dark : r_main, k + 1 == depth ? 2 : 5);
            }
        // the eaves: the edge of the roof over the wall, and its shade on the
        // wall below; thatch ends in a thick, rounded edge
        for (int x = 0; x < W; ++x) {
            if (s.roof == 3) {
                p.put(x, g.eave - 3, r_main, 6);
                p.put(x, g.eave - 2, r_main, 6);
                p.put(x, g.eave - 1, r_main, 5);
                p.put(x, g.eave, r_main, 3);
                p.put(x, g.eave + 1, r_dark, 1);
                if (floor_mod(x * 7 + static_cast<int>(s.seed & 15), 11) < 4) p.put(x, g.eave + 2, r_dark, 2);
                continue;
            }
            p.put(x, g.eave - 1, r_main, 6);
            p.put(x, g.eave, r_dark, 2);
            p.put(x, g.eave + 1, r_dark, 1);
        }
        for (int y = g.eave + 2; y < g.eave + 8; ++y)
            for (int x = x0; x < x1; ++x) p.shade(x, y, y < g.eave + 5 ? -2 : -1);
        if (snowy) {
            // a lip of snow over the eaves, and icicles under it where a
            // chaotic rule (30) says, of a length that it says too
            std::vector<uint8_t> start(static_cast<std::size_t>(W), 0);
            for (int x = 0; x < W; ++x) start[static_cast<std::size_t>(x)] = static_cast<uint8_t>(hash3(s.seed, x, 31) & 1);
            const Grid rule30 = elementary(30, start, 6);
            for (int x = 0; x < W; ++x) {
                p.put(x, g.eave - 2, kSnow, 7);
                p.put(x, g.eave - 1, kSnow, 8);
                if (hash3(s.seed, x, 5) % 3) p.put(x, g.eave, kSnow, 6);
                if (x < x0 + 1 || x >= x1 - 1 || !rule30.get(x, 5) || rule30.get(x - 1, 5)) continue;
                int len = 2;
                for (int r = 0; r < 4; ++r) len += rule30.get(x, r);
                for (int k = 0; k < len; ++k) p.put(x, g.eave + 2 + k, kIce, k == 0 ? 7 : (k + 1 == len ? 4 : 6));
            }
        }
    } else {
        // a gable facing the front: two slopes, their courses along the ends
        // of the house, their shingles in lines that run back from the barge boards
        for (int x = 0; x < W; ++x) {
            const int b = g.barge(x);
            const bool left = x < W / 2;
            for (int y = std::max(0, b - g.D); y < b + 2; ++y) {
                if (y >= b - 1) {
                    p.put(x, y, board, y == b - 1 ? (left ? 6 : 5) : (y == b ? (left ? 5 : 3) : 2));  // the barge board
                    continue;
                }
                if (g.d(x) <= 1) {
                    const int tone = x == W / 2 - 2 ? 7 : (x == W / 2 - 1 ? 6 : (x == W / 2 ? 4 : 2));
                    if (snowy) p.put(x, y, x < W / 2 ? kSnow : kSnowShade, tone + 1);
                    else p.put(x, y, r_main, tone);  // the ridge
                    continue;
                }
                const int v = left ? x : W - 1 - x;
                if (v <= 1) {
                    p.put(x, y, r_main, left ? 6 : 2);  // the edge of the eaves
                    continue;
                }
                shingle(x, y, left ? kLeftSlope : kRightSlope, y - b, v, left ? 1 : -1);
            }
            for (int y = b + 2; y < b + 6; ++y)  // the barge board's shade on the gable
                if (x >= x0 && x < x1) p.shade(x, y, y < b + 4 ? -2 : -1);
        }
    }
    // Moss on a worn roof, in clumps that a majority rule grows, where the
    // damp stays: low on the slopes, near the eaves, and on the far slope and
    // the hip in shade, which the sun does not dry. On an old roof the clumps
    // are larger and reach further up.
    if (weather >= 1) {
        const Grid clumps = L.blobs(3, life_rule("B4678/S35678"), weather >= 2 ? 0.46 : 0.42, 30);
        const int reach = weather >= 2 ? 44 : 28;  // how far up from the eaves
        const auto moss_at = [&](int x, int y) {
            if (!p.in(x, y) || !layout_at(clumps, x, y)) return false;
            switch (slope.get(x + p.M, y + p.M)) {
                case 1 + kNearSlope: return g.eave - 1 - y < reach;
                case 1 + kLeftHip:
                case 1 + kLeftSlope: return x < reach / 2;  // in the sun: only by the eaves
                case 1 + kFarSlope:
                case 1 + kRightHip:
                case 1 + kRightSlope: return true;  // in shade
                default: return false;
            }
        };
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (!moss_at(x, y)) continue;
                const bool lit = !moss_at(x, y - 1) || !moss_at(x - 1, y), dark = !moss_at(x, y + 1) || !moss_at(x + 1, y);
                p.put(x, y, kMoss, lit && !dark ? 6 : (dark && !lit ? 3 : (hash3(s.seed, x, y) % 5 == 0 ? 4 : 5)));
            }
    }

    // ---- the shadow on the ground: what stands, moved right and a little down
    {
        const Canvas before = p.c;
        const auto stood = [&](int x, int y) {
            if (!p.in(x, y)) return false;
            return before.px[p.at(x, y)].ramp > kShade2;
        };
        for (int y = -p.M; y < H + p.M; ++y)
            for (int x = -p.M; x < W + p.M; ++x) {
                if (stood(x, y)) continue;
                int near = 0;
                for (int k = 1; k <= 9 && !near; ++k)
                    if (stood(x - k, y - (k + 1) / 2)) near = k;
                if (near) p.put(x, y, near <= 5 ? kShade : kShade2, 4);
            }
    }
    // ---- the chimney
    int flue_x, flue_y;
    {
        int cx, base, top;
        if (s.shape == 2) {
            cx = W / 2 + W / 6;
            base = g.barge(cx) - g.D / 2;
            top = g.barge(cx) - g.D - 6;
        } else {
            cx = rng.chance(0.5) ? W / 3 : W - W / 3;
            if (s.shape == 1) cx = std::clamp(cx, g.xi + 8, W - g.xi - 8);
            base = g.ridge_bot + 10;
            top = g.ridge_top - 20;
        }
        const int cw = 12, a = cx - cw / 2;
        for (int y = top + 6; y < base + 6; ++y)
            for (int x = a + cw; x < a + cw + 5; ++x) p.shade(x, y, x < a + cw + 3 ? -2 : -1);  // its shade on the roof
        for (int y = top + 3; y < base; ++y)
            for (int x = a; x < a + cw; ++x) {
                const int v = y - (top + 3), u = x - a;
                const int course = v / 4, lv = v % 4;
                const int lu = (u + (course % 2) * 3) % 6;
                if (lv == 3 || lu == 5) {
                    p.put(x, y, kMortar, 4);
                    continue;
                }
                int tone = lv == 0 ? 6 : 5;
                if (u < 3) tone += 1;
                else if (u >= cw - 3) tone -= 2;
                p.put(x, y, kBrick, tone);
            }
        for (int y = top; y < top + 3; ++y)
            for (int x = a - 1; x < a + cw + 1; ++x) p.put(x, y, kStonePale, y == top ? 7 : (y == top + 1 ? 5 : 3));
        p.rect(a + 2, top - 2, a + cw - 2, top, kStonePale, 6);
        p.rect(a + 3, top - 2, a + cw - 3, top - 1, kJoint, 1);
        if (snowy) {
            for (int x = a - 1; x < a + cw + 1; ++x) p.put(x, top, kSnow, 8), p.put(x, top - 1, kSnow, x < a + 2 || x >= a + cw - 2 ? 7 : 8);
            p.rect(a + 3, top - 2, a + cw - 3, top - 1, kJoint, 1);
        }
        flue_x = cx;
        flue_y = top - 2;
    }

    if (s.smoke == 1) smoke(p, flue_x, flue_y, frame);
}

}  // namespace

Image draw_building(const Building& b, const Tint& tint, uint64_t map_seed, int weather, int frame) {
    const Building s = settled(b, map_seed);
    Pic p(32 * s.w, 32 * s.h, kBuildingReach);
    const int w = std::clamp(weather, 0, 2), f = ((frame % kSmokeFrames) + kSmokeFrames) % kSmokeFrames;
    draw_house(p, s, tint, w, f);
    return render(p.c, house_inks(tint));
}

Image draw_buildings(const std::vector<Building>& list, int W, int H, const Tint& tint, uint64_t map_seed, int weather, int frame) {
    Image img;
    img.resize(W * kBuildingTile, H * kBuildingTile);
    std::vector<std::size_t> order(list.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const Building &p = list[a], &q = list[b];
        return p.y + p.h != q.y + q.h ? p.y + p.h < q.y + q.h : p.x < q.x;
    });
    for (const std::size_t i : order) {
        const Building& b = list[i];
        over_at(img, draw_building(b, tint, map_seed, weather, frame), b.x * kBuildingTile - kBuildingReach, b.y * kBuildingTile - kBuildingReach);
    }
    return img;
}

std::vector<BuildingOpening> building_openings(const Building& b, uint64_t map_seed) {
    const Building s = settled(b, map_seed);
    const Geo g = geometry(s);
    FeatureRng rng(s.seed, salt("house"));
    const Plan plan = plan_front(s, g, rng, false);
    std::vector<BuildingOpening> out;
    const int ox = s.x * kBuildingTile, oy = s.y * kBuildingTile;
    for (const Opening& o : plan.open) out.push_back({o.door, ox + o.cx - o.half, oy + o.top, ox + o.cx + o.half, oy + o.bottom});
    return out;
}

int building_frames(const std::vector<Building>& list, uint64_t map_seed) {
    for (const Building& b : list)
        if (settled(b, map_seed).smoke == 1) return kSmokeFrames;
    return 1;
}

std::vector<PixelRect> building_keep_out(const std::vector<Building>& list) {
    std::vector<PixelRect> out;
    for (const Building& b : list)
        out.push_back({b.x * kBuildingTile, b.y * kBuildingTile - 16, (b.x + b.w) * kBuildingTile + 10, (b.y + b.h) * kBuildingTile + 10});
    return out;
}

}  // namespace spritegen::tiles
