// Tile generator: everyday objects (see objects.hpp): crates, barrels, street
// lamps, signs, and goods piled up by a door.
//
// Each is put together from solids (solids.hpp), whose skins lay boards,
// staves, hoops, ribs, straps and panes on their surfaces, seen in the view of
// what stands (tops at a half). Sizes are those of the town, a metre a tile's
// width (32 pixels on tiles of 32; a tile is two metres back): a crate of 0.8 m, a
// barrel 0.6 m across and 0.9 m high, a lamp of 2.8 m, a sign whose board
// hangs at a man's height. What would not read at 16 pixels (the brace of a
// crate, the weave of a sack, soot and rust in specks) is left out there.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/rng.hpp"

namespace spritegen::tiles::building_detail {

namespace {

// The flicker of a flame in the loop: a tone more or less in some frames.
const int kFlicker[kSmokeFrames] = {0, 0, 1, 0, 0, -1, 0, 0};
const int kHum[kSmokeFrames] = {0, 0, 0, 0, 1, 0, 0, 0};

int cell(double v) { return static_cast<int>(std::floor(v)); }

// Iron in the weather: its tone, a hard highlight where it turns the light
// toward the viewer, rust in patches with the years.
Paint iron(const Surf& f, uint64_t id, const Look& look, int extra = 0) {
    int tone = f.band + extra;
    if (sheen(f.n) > 0.975) tone = std::max(tone + 2, 7);
    if (look.weather >= 1 && hash3(id, floor_div(cell(f.u) + 512, 3), floor_div(cell(f.v) + 512, 3)) % (look.weather >= 2 ? 4 : 11) == 0) return Paint{kRust, tone - 1};
    return Paint{kIron, tone};
}

}  // namespace

// ============================================================ the parts ==

double crate_side(const Scale& S) { return S.px(26); }

void crate(const Scale& S, Solids& so, V3 at, double c, int make, uint64_t id, const Look& look, bool top) {
    const Projection V = so.view();
    const int n = static_cast<int>(c);
    // the rows of the screen its top shows (half as many as its front, in the view of what stands): the battens, straps
    // and rivets across the top are counted in them, so that they read as they do on the front
    const int m = std::max(2, static_cast<int>(std::floor(V.rows_back(c))));
    const int bw = S.pick(1, 2, 3), board = S.pick(3, 4, 5), strap = S.pick(1, 2, 2), rivet = S.pick(3, 4, 4);
    const bool iron_bound = make == 1;
    const uint8_t wood = wood_of(look);
    const int darker = iron_bound ? 1 : 0;  // the wood of an iron-bound crate is darker
    const int s0 = n / 3, s1 = n - 1 - n / 3;  // the straps across an iron-bound crate
    so.box(at, V3{at.x + c, at.y + c, at.z + c}, [=](const Surf& f) -> Paint {
        const bool up = f.face == Face::top;
        // u across the face from its west edge; v rows of the screen down the top from its north edge, or up the front
        // from its foot
        const int rows = up ? m : n;
        const int u = std::clamp(cell(f.u), 0, n - 1), v = std::clamp(cell(up ? V.rows_back(f.v) : f.v), 0, rows - 1);
        if (up && top && look.snowy) return Paint{kSnow, v >= rows - 1 ? 8 : 7};
        const int base = f.band - (up ? 1 : 0) - darker;  // boards: 6 on the top, 4 on the front
        const bool edge = u < bw || u >= n - bw || v < bw || v >= rows - bw;
        if (!up && v == 0) return Paint{wood, base - 2};  // the seam where it stands on the ground, or on another crate
        if (iron_bound) {
            // bound with iron over its edges and by two straps across every face, riveted along them
            const bool across = (u >= s0 && u < s0 + strap) || (u <= s1 && u > s1 - strap);
            if (edge || across) {
                const bool rivet_here = across && !edge && floor_mod(v, rivet) == rivet / 2 && S.T > 16;
                return iron(f, id, look, rivet_here ? 2 : 1);
            }
        } else {
            if (edge) return Paint{wood, base + 1};                                        // battens round the face
            if (!up && S.T > 16 && std::abs(u - v) < bw) return Paint{wood, base + 1};     // a brace across the front
        }
        // the boards of the top run north and south, those of the front across it, a dark gap between two
        const int row = up ? u - bw : v - bw;
        if (floor_mod(row, board) == board - 1) return Paint{wood, base - 2};
        if (look.weather >= 2 && !up && at.z == 0 && v < bw + 2 && hash3(id, u, 99) % 3 == 0) return Paint{kGrime, 4};  // grime, at the foot of a crate on the ground
        int tone = base;
        if (hash3(id, up ? 1 : 2, floor_div(row, board)) % (look.weather >= 1 ? 3 : 5) == 0) tone -= 1;  // a board darker than the rest
        return Paint{wood, tone};
    });
}

void barrel(const Scale& S, Solids& so, V3 foot, int make, int paint, uint64_t id, const Look& look) {
    const Projection V = so.view();
    const double h = S.d(28.8);
    if (make == 1) {
        // an iron drum: two rolling ribs and a rim at each end, painted, rusting with the years
        const double r = S.d(9.0);
        const uint8_t coat = static_cast<uint8_t>(kGreen + std::clamp(paint, 0, 3));
        const int top = cell(h), rib1 = cell(h / 3), rib2 = cell(2 * h / 3);
        so.cylinder(foot, r, h, [=](const Surf& f) -> Paint {
            if (f.face == Face::top) {
                if (look.snowy) return Paint{kSnow, 7};
                // the rim, lit; the groove inside it (not on tiles of 16, where it would ring a dot): a pixel each, round the
                // ellipse the top shows as
                return Paint{coat, on_rim(V, f.u, f.v, r, 1.0) ? 6 : (on_rim(V, f.u, f.v, r, 2.0) && !S.small() ? 3 : 5)};
            }
            const int v = cell(f.v);
            int tone = f.band;
            if (v == rib1 || v == rib2 || v == top - 1) tone += 1;      // the lit tops of the ribs and of the rim
            else if (v == rib1 - 1 || v == rib2 - 1 || v == 0) tone -= 1;  // their undersides
            if (sheen(f.n) > 0.975) tone = std::max(tone + 2, 7);
            if (look.weather >= 1 && hash3(id, floor_div(cell(f.u) + 512, 3), floor_div(v, 3)) % (look.weather >= 2 ? 4 : 9) == 0) return Paint{kRust, tone - 1};
            return Paint{coat, tone};
        });
        return;
    }
    // staves bound with hoops, a little wider round the middle; the head of boards inside the chime
    const double wide = S.d(9.6), end = S.d(8.0);
    const Profile bulge = [=](double s) {
        const double k = 2 * s / h - 1;
        return end + (wide - end) * (1 - k * k);
    };
    const uint8_t wood = wood_of(look);
    const int stave = S.pick(3, 4, 5);
    const double hoop = S.pick(1.0, 1.5, 2.0), hoops[2] = {std::floor(h * 0.16), std::floor(h * 0.84) - hoop};
    const double chime = S.pick(1.0, 1.0, 1.5), groove = S.pick(1.8, 2.0, 2.6);
    so.revolve(foot, h, bulge, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) {
            if (look.snowy) return Paint{kSnow, 7};
            // the chime, the ends of the staves, lit round the head; inside it a groove and the boards of the head, a
            // board as many rows of the screen as a stave is pixels wide (on tiles of 16 the head is plain: a few dark
            // pixels on so small a disc would look back like eyes)
            if (on_rim(V, f.u, f.v, end, chime)) return Paint{wood, 6};
            if (S.small()) return Paint{wood, 5};
            if (on_rim(V, f.u, f.v, end, groove)) return Paint{wood, 3};
            return Paint{wood, floor_mod(cell(V.rows_back(f.v)) + 64, stave) == 0 ? 4 : 5};
        }
        for (const double y : hoops)
            if (f.v >= y && f.v < y + hoop) {
                const bool rust = look.weather >= 1 && hash3(id, cell(f.u) + 512, cell(y)) % (look.weather >= 2 ? 2 : 5) == 0;
                return Paint{rust ? static_cast<uint8_t>(kRust) : static_cast<uint8_t>(kIron), f.band + (f.v >= y + hoop - 1 ? 1 : 0)};
            }
        return Paint{wood, f.band - (floor_mod(cell(f.u) + 512, stave) == 0 ? 1 : 0)};  // a seam between two staves
    });
}

void sack(const Scale& S, Solids& so, V3 foot, uint64_t id, const Look& look) {
    (void)id;
    const double R = S.d(8.0), h = S.d(13.0);
    const Profile body = [=](double s) {
        const double k = (s - 0.42 * h) / (0.6 * h);
        return R * std::sqrt(std::max(0.0, 1 - k * k));
    };
    const bool weave = S.T > 16;
    so.revolve(foot, h, body, [=](const Surf& f) -> Paint {
        if (f.face == Face::top && look.snowy) return Paint{kSnow, 7};
        return Paint{kSack, f.band - (weave && floor_mod(cell(f.u) + 512 + cell(f.v), 4) == 0 ? 1 : 0)};
    });
    // the neck, tied with string
    so.cylinder(V3{foot.x, foot.y, foot.z + h}, S.pick(0.6, 1.2, 1.6), S.d(2.5), [=](const Surf& f) -> Paint {
        if (f.face == Face::top) return Paint{look.snowy ? static_cast<uint8_t>(kSnow) : static_cast<uint8_t>(kSack), 6};
        return Paint{kSack, f.band - 1};
    });
}

namespace {

// ================================================================ crate ==

void settle_crate(Building& b, FeatureRng& rng) {
    const int make = rng.chance(0.35) ? 1 : 0;
    if (b.wall < 0) b.wall = make;
    const double pick = rng.uniform();
    if (b.storeys < 0) b.storeys = pick < 0.5 ? 0 : (pick < 0.8 ? 1 : 2);
}

void draw_crate(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const double c = crate_side(S), at = std::floor((S.T - c) / 2);
    for (int k = 0; k <= b.storeys; ++k) {
        // a crate on another stands a little askew of it, where the tiles are large enough to show it
        double dx = 0;
        if (k > 0 && !S.small()) dx = static_cast<double>(static_cast<int>(hash3(b.seed, k, 5) % 3) - 1) * S.px(2);
        crate(S, so, V3{at + dx, at, k * c}, c, b.wall, hash3(b.seed, k, 1), look, k == b.storeys);
    }
    finish(so, 0);
}

int crate_height(const Scale& S, const Building& b) { return static_cast<int>(crate_side(S)) * (b.storeys + 1) + S.px(4); }

// =============================================================== barrel ==

void settle_barrel(Building& b, FeatureRng& rng) {
    const int make = rng.chance(0.4) ? 1 : 0;
    if (b.wall < 0) b.wall = make;
    const int two = rng.chance(0.4) ? 1 : 0;
    if (b.storeys < 0) b.storeys = two;
    const int paint = rng.below(4);
    if (b.paint < 0) b.paint = paint;
}

void draw_barrel(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const double T = S.T;
    if (b.storeys == 0) {
        barrel(S, so, V3{T * 0.5, T * 0.5, 0}, b.wall, b.paint, hash3(b.seed, 0, 1), look);
    } else {
        // two to a tile: they stand on its diagonal, touching
        barrel(S, so, V3{std::floor(T * 0.29), std::floor(T * 0.31), 0}, b.wall, b.paint, hash3(b.seed, 0, 1), look);
        barrel(S, so, V3{std::floor(T * 0.71), std::floor(T * 0.69), 0}, b.wall, b.paint, hash3(b.seed, 1, 1), look);
    }
    finish(so, 0);
}

int barrel_height(const Scale& S, const Building&) { return static_cast<int>(std::ceil(S.d(28.8))) + S.px(4); }

// The top of a barrel standing on (x, y), in the view V: a level circle, so an ellipse twice as wide as it is deep on the
// screen, plain (a rim, and at 24 and 32 a groove inside it: no dot).
Round barrel_top(const Scale& S, const Projection& V, double x, double y, int make) {
    Round r;
    r.what = Round::top;
    r.x = x, r.y = V.row(V3{x, y, S.d(28.8)});
    r.r = make == 1 ? S.d(9.0) : S.d(8.0);
    r.ry = V.rows_back(r.r);
    r.plain = true;
    return r;
}

std::vector<Round> barrel_rounds(const Scale& S, const Building& b, int) {
    const double T = S.T;
    const Projection V = object_view(S, b);
    if (b.storeys == 0) return {barrel_top(S, V, T * 0.5, T * 0.5, b.wall)};
    return {barrel_top(S, V, std::floor(T * 0.29), std::floor(T * 0.31), b.wall), barrel_top(S, V, std::floor(T * 0.71), std::floor(T * 0.69), b.wall)};
}

// ================================================================= lamp ==

void settle_lamp(Building& b, FeatureRng& rng) {
    const int make = rng.chance(0.3) ? 1 : 0;
    if (b.wall < 0) b.wall = make;
}

void draw_lamp(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    // the foot in the middle of the tile (a post of an odd width stands on the middle of a pixel)
    const double cx = S.pick(8.0, 12.5, 16.5), cy = std::floor(S.T * 0.5), post = S.pick(0.9, 1.2, 1.4);
    const uint64_t id = b.seed;
    const auto metal = [=](const Surf& f) { return iron(f, id, look); };
    const bool lit = look.dusk;
    if (b.wall == 0) {
        // a lantern on an iron post: a plinth, a flared foot, the post with a bar for a ladder, the lantern of glass under its roof
        const double base = S.d(4.0), base_h = S.d(7.0), flare = S.d(6.0), r0 = S.d(2.8), top = S.d(70.0);
        so.box(V3{cx - base, cy - base, 0}, V3{cx + base, cy + base, base_h}, metal);
        so.revolve(V3{cx, cy, base_h}, flare, [=](double s) {
            const double k = s / flare;
            return r0 + (post - r0) * k * (2 - k);
        }, metal);
        so.cylinder(V3{cx, cy, base_h + flare}, post, top - base_h - flare, metal);
        const double bar = S.d(63.0), reach = S.d(5.0);
        so.lying(V3{cx - reach, cy, bar}, V3{cx + reach, cy, bar}, S.pick(0.6, 0.8, 1.0), metal);
        // (the glass a little wider than in proportion on small tiles, so that it reads as glass and not as a dark block)
        const double half = S.pick(2.5, 3.5, 4.5), glass = S.d(13.0);
        so.box(V3{cx - half, cy - half, top}, V3{cx + half, cy + half, top + glass}, [=](const Surf& f) -> Paint {
            if (f.face == Face::top) return metal(f);
            if (f.u < 1.0 || f.u > 2 * half - 1.0 || f.v < 1.0 || f.v > glass - 1.0) return metal(f);  // the frame
            // one pane: at dusk the flame behind it, flickering a little; by day the glass shows the sky, pale in a dark
            // frame, in two tones: lighter in its upper west corner, toward the light
            if (lit) return Paint{kLamp, std::clamp(7 + kFlicker[look.frame] - (f.v < glass / 3 ? 1 : 0), 0, 8)};
            return Paint{kSky, f.u + (glass - f.v) < (2 * half + glass) / 3 ? 7 : 5};
        });
        const double roof = S.d(4.5), eave = half + S.pick(0.75, 1.0, 1.5);
        so.pyramid(V3{cx, cy, top + glass}, eave, eave, roof, [=](const Surf& f) -> Paint {
            if (look.snowy && f.slope != 0) return Paint{kSnow, f.band + 1};
            if (look.snowy) return Paint{kSnow, f.band + 2};
            return metal(f);
        });
        so.revolve(V3{cx, cy, top + glass + roof - S.d(1.0)}, S.d(3.0), [=](double s) {
            const double k = s / S.d(3.0);
            return S.d(1.1) * std::sqrt(std::max(0.0, 1 - (2 * k - 1) * (2 * k - 1))) + 0.35;
        }, metal);
    } else {
        // an electric lamp: a post on a round base, an arm, and at its end a globe of opal glass under a small cap (a
        // lamp under a wide shade would hide its light from a viewer above)
        const double base_h = S.d(6.0), top = S.d(86.0);
        so.cylinder(V3{cx, cy, 0}, S.d(3.2), base_h, metal);
        so.cylinder(V3{cx, cy, base_h}, post, top - base_h, metal);
        so.revolve(V3{cx, cy, top}, S.d(2.0), [=](double s) { return (post + 0.3) * std::sqrt(std::max(0.0, 1 - s / S.d(2.0))); }, metal);
        const double dir = (hash3(b.seed, 0, 7) & 1) ? 1.0 : -1.0, arm = S.d(9.0), az = top - S.d(3.0), R = S.pick(2.2, 3.0, 3.6), cap = S.d(2.0);
        so.lying(V3{cx, cy, az}, V3{cx + dir * arm, cy, az}, S.pick(0.6, 0.8, 1.0), metal);
        const double hx = std::floor(cx + dir * arm) + 0.5;
        so.cylinder(V3{hx, cy, az - cap}, S.pick(1.2, 1.6, 2.0), cap + S.pick(0.6, 0.8, 1.0), [=](const Surf& f) -> Paint {
            if (look.snowy && f.face == Face::top) return Paint{kSnow, 7};
            return metal(f);
        });
        so.revolve(V3{hx, cy, az - cap - 2 * R}, 2 * R, [=](double s) {
            const double k = s / R - 1;
            return R * std::sqrt(std::max(0.0, 1 - k * k));
        }, [=](const Surf& f) -> Paint {
            if (lit) return Paint{kBulb, std::clamp(7 + kHum[look.frame] + (f.band >= 6 ? 1 : 0), 0, 8)};
            return Paint{kWhite, std::clamp(f.band, 3, 7)};
        });
    }
    finish(so, 0);
}

int lamp_height(const Scale& S, const Building&) { return static_cast<int>(std::ceil(S.d(92.0))) + S.px(2); }

bool lamp_moves(const Building&, const Look& look) { return look.dusk; }

// The light of a lamp: one, on its post or at the end of its arm, where the screen shows it.
std::vector<Round> lamp_rounds(const Scale& S, const Building& b, int) {
    Round r;
    r.what = Round::lamp;
    r.plain = false;
    const Projection V = object_view(S, b);
    const double cx = S.pick(8.0, 12.5, 16.5), cy = std::floor(S.T * 0.5);
    if (b.wall == 0) {
        const double half = S.pick(2.5, 3.5, 4.5);
        r.x = cx, r.y = V.row(V3{cx, cy + half, S.d(70.0) + S.d(6.5)}), r.r = r.ry = half;  // the middle of the south face of its glass
    } else {
        const double dir = (hash3(b.seed, 0, 7) & 1) ? 1.0 : -1.0, R = S.pick(2.2, 3.0, 3.6);
        r.x = std::floor(cx + dir * S.d(9.0)) + 0.5, r.y = V.row(V3{r.x, cy, S.d(83.0) - S.d(2.0) - R}), r.r = r.ry = R;  // the middle of its globe
    }
    return {r};
}
bool still(const Building&, const Look&) { return false; }

// ================================================================= sign ==

void settle_sign(Building& b, FeatureRng& rng) {
    const double pick = rng.uniform();
    if (b.shape < 0) b.shape = pick < 0.5 ? 0 : (pick < 0.8 ? 1 : 2);
    const int points = rng.chance(0.5) ? 1 : 0;
    if (b.roof < 0) b.roof = points;
    const int paint = rng.below(4);
    if (b.paint < 0) b.paint = paint;
}

void draw_sign(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const double T = S.T, cy = std::floor(T * 0.5);
    const bool two = b.w >= 2;
    const double post = S.pick(1.0, 1.5, 2.0), top = S.d(50.0), board_h = std::round(S.d(two ? 16.0 : 14.0));
    const double width = std::round(S.d(two ? 54.0 : 24.0)), thick = S.pick(1.0, 2.0, 2.0);
    const double mid = b.w * T * 0.5, bx0 = std::floor(mid - width / 2), bx1 = bx0 + width;
    const uint8_t wood = wood_of(look), coat = static_cast<uint8_t>(kGreen + std::clamp(b.paint, 0, 3));
    const uint64_t id = b.seed;
    // the posts: square, of wood, standing a little above the board
    std::vector<double> posts;
    if (two) posts = {bx0 + std::round(S.d(6.0)), bx1 - std::round(S.d(6.0))};
    else posts = {mid};
    for (const double x : posts)
        so.box(V3{x - post, cy - post, 0}, V3{x + post, cy + post, top + S.d(2.0)}, [=](const Surf& f) -> Paint {
            if (f.face == Face::top) return look.snowy ? Paint{kSnow, 7} : Paint{wood, 6};
            if (look.weather >= 2 && f.v < S.d(4.0) && hash3(id, cell(f.u), cell(f.v)) % 3 == 0) return Paint{kGrime, 4};
            return Paint{wood, f.band + (f.u < 1 ? 1 : 0)};
        });
    // the board, in front of the posts: its edge of bare wood, its face painted, and on it an arrow, bars or nothing
    const int n = static_cast<int>(width), m = static_cast<int>(board_h);
    const int margin = S.pick(2, 3, 4), mv = m / 2, shaft = S.pick(0, 1, 1), head = S.pick(3, 5, 6) + (two ? S.pick(1, 2, 2) : 0), half = S.pick(2, 3, 4);
    const int bar = S.pick(1, 1, 2), bars = S.T > 16 ? 3 : 2;
    const bool east = b.roof == 0;
    const auto figure = [=](int u, int v) {
        if (b.shape == 0) {
            const int w = east ? u : n - 1 - u;  // along the arrow, from its tail
            const int tip = n - 1 - margin;
            if (w >= tip - head + 1 && w <= tip) return std::abs(v - mv) * head <= (tip - w) * half + half / 2;  // its head
            return w >= margin && w <= tip - head && std::abs(v - mv) <= shaft;                                 // its shaft
        }
        if (b.shape == 1) {
            // bars of paint, as lines of writing would lie, of three lengths (never letters)
            static const int kLength[3] = {100, 64, 82};
            const int pitch = std::max(2, (m - 2 * margin + 1) / bars);
            for (int k = 0; k < bars; ++k) {
                const int row = m - 1 - margin - k * pitch;
                if (v <= row && v > row - bar && u >= margin && u < margin + (n - 2 * margin) * kLength[k] / 100) return true;
            }
        }
        return false;
    };
    so.box(V3{bx0, cy + post, top - board_h}, V3{bx1, cy + post + thick, top}, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) return look.snowy ? Paint{kSnow, 7} : Paint{wood, 6};
        const int u = std::clamp(cell(f.u), 0, n - 1), v = std::clamp(cell(f.v), 0, m - 1);
        if (u == 0 || u == n - 1 || v == 0 || v == m - 1) return Paint{wood, v == m - 1 ? 6 : 4};
        if (look.weather >= 2 && hash3(id, u / 2, v / 2 + 17) % 6 == 0) return Paint{wood, 4};  // where the paint has flaked
        if (figure(u, v)) return Paint{kWhite, 7};
        return Paint{coat, f.band + 1};
    });
    finish(so, 0);
}

int sign_height(const Scale& S, const Building&) { return static_cast<int>(std::ceil(S.d(52.0))) + S.px(4); }

}  // namespace

// ================================================================ goods ==

// Laid out by Eden growth on cells a metre square (two rows of them to a tile
// of the rectangle, which is two metres back): from a cell on the back row,
// each step takes a cell next to those taken, at random, until most of the
// rectangle is taken, its front row too. The cells taken first hold the
// highest stacks, and a stack in front of another is lower than what stands
// there (a barrel, on the ground, counts as a crate; a single crate, lower
// than a cell is deep, may stand before anything), so the pile falls toward
// the front and hides nothing behind it. In metres: the same at every size.
std::vector<Good> plan_goods(const Building& b) {
    FeatureRng rng(b.seed, salt("goods_plan"));
    const int W = b.w, H = goods_rows(b), n = W * H;
    std::vector<int> when(static_cast<std::size_t>(n), -1), order;
    const int start = rng.below(W);
    when[static_cast<std::size_t>(start)] = 0;
    order.push_back(start);
    const int share = 70 + rng.below(31);
    const int want = std::max(1, (n * share + 50) / 100);
    // until most of the rectangle is taken, and its front row (so the pile stands on the front of its ground too)
    const auto front = [&] {
        for (int i = 0; i < W; ++i)
            if (when[static_cast<std::size_t>((H - 1) * W + i)] >= 0) return true;
        return false;
    };
    while (static_cast<int>(order.size()) < want || !front()) {
        std::vector<int> next;
        for (int c = 0; c < n; ++c) {
            if (when[static_cast<std::size_t>(c)] >= 0) continue;
            const int i = c % W, j = c / W;
            const auto taken = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < H && when[static_cast<std::size_t>(y * W + x)] >= 0; };
            if (taken(i - 1, j) || taken(i + 1, j) || taken(i, j - 1) || taken(i, j + 1)) next.push_back(c);
        }
        if (next.empty()) break;
        const int c = next[static_cast<std::size_t>(rng.below(static_cast<int>(next.size())))];
        when[static_cast<std::size_t>(c)] = static_cast<int>(order.size());
        order.push_back(c);
    }
    // what each cell holds, in the order the cells were taken
    struct Pick {
        int what, jx, jy, make, paint, two;
        uint64_t id;
    };
    std::vector<Pick> picks;
    std::vector<int> what_in(static_cast<std::size_t>(n), -1);
    for (std::size_t k = 0; k < order.size(); ++k) {
        Pick q;
        const double pick = rng.uniform();
        q.what = pick < 0.5 ? 0 : (pick < 0.78 ? 1 : 2);
        q.jx = rng.below(3) - 1;
        q.jy = rng.below(3) - 1;
        q.make = rng.chance(0.25) ? 1 : 0;
        q.paint = rng.below(4);
        q.two = rng.chance(0.5) ? 1 : 0;
        q.id = rng.next();
        picks.push_back(q);
        what_in[static_cast<std::size_t>(order[k])] = q.what;
    }
    // the cells taken first the highest; and none as high as what stands behind it (barrels stand on the ground, a
    // crate high), so that the pile falls toward the front
    // crates stand three high only on the back row of a pile two rows deep, and two high elsewhere: a stack of three
    // in the open, alone or in a pile of one row, looks like a pillar
    const int high = std::clamp(b.storeys + 1, 1, 3);
    std::vector<int> stacks(static_cast<std::size_t>(n), 0);
    for (std::size_t k = 0; k < order.size(); ++k) {
        const int c = order[k];
        stacks[static_cast<std::size_t>(c)] = std::min(std::max(1, high - static_cast<int>(3 * k / order.size())), c < W && H >= 2 ? 3 : 2);
    }
    for (int c = W; c < n; ++c) {
        const std::size_t front = static_cast<std::size_t>(c), back = static_cast<std::size_t>(c - W);
        if (stacks[front] == 0 || stacks[back] == 0) continue;
        const int behind = what_in[back] == 1 ? 1 : stacks[back];
        stacks[front] = std::min(stacks[front], std::max(1, behind - 1));
    }
    // and a stack of three on the back row has something before it, or it comes down to two
    for (int c = 0; c < W && H >= 2; ++c)
        if (stacks[static_cast<std::size_t>(c)] == 3 && stacks[static_cast<std::size_t>(c + W)] == 0) stacks[static_cast<std::size_t>(c)] = 2;
    std::vector<Good> out;
    for (std::size_t k = 0; k < order.size(); ++k) {
        const int c = order[k];
        const double i = c % W + 0.5, j = c / W + 0.5;
        const int stack = stacks[static_cast<std::size_t>(c)];
        const Pick& q = picks[k];
        const int what = q.what, jx = q.jx, jy = q.jy, make = q.make, paint = q.paint, two = q.two;
        const uint64_t id = q.id;
        const double x = i + 0.04 * jx, y = j + 0.04 * jy;
        if (what == 0) {
            for (int l = 0; l < stack; ++l) out.push_back({0, x, y, l, make, paint, id + static_cast<uint64_t>(l)});
        } else if (what == 1) {
            // barrels stand on the ground, one or two to a cell
            if (two) {
                out.push_back({1, i - 0.21, j - 0.19, 0, make, paint, id});
                out.push_back({1, i + 0.21, j + 0.19, 0, make, paint, id + 1});
            } else {
                out.push_back({1, x, y, 0, make, paint, id});
            }
        } else {
            // sacks: on the crates of their cell, or on the ground, one or two
            for (int l = 0; l + 1 < stack; ++l) out.push_back({0, x, y, l, make, paint, id + static_cast<uint64_t>(l)});
            if (stack > 1 || !two) out.push_back({2, x, y, stack - 1, 0, 0, id + 7});
            else {
                out.push_back({2, i - 0.22, j - 0.02, 0, 0, 0, id + 7});
                out.push_back({2, i + 0.2, j + 0.06, 0, 0, 0, id + 8});
            }
        }
    }
    return out;
}

namespace {

void settle_goods(Building& b, FeatureRng& rng) {
    const double pick = rng.uniform();
    if (b.storeys < 0) b.storeys = pick < 0.15 ? 0 : (pick < 0.5 ? 1 : 2);
}

void draw_goods(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const double T = S.T, c = crate_side(S);
    const std::vector<Good> goods = plan_goods(b);
    for (std::size_t k = 0; k < goods.size(); ++k) {
        const Good& g = goods[k];
        // (on the ground of the view: its back edge at y = -T h)
        const double x = g.x * T, y = (g.y - b.h) * T;
        // is anything stacked on it?
        bool covered = false;
        for (const Good& o : goods) covered = covered || (o.x == g.x && o.y == g.y && o.level == g.level + 1);
        if (g.what == 0) crate(S, so, V3{std::floor(x - c / 2 + 0.5), std::floor(y - c / 2 + 0.5), g.level * c}, c, g.make, g.id, look, !covered);
        else if (g.what == 1) barrel(S, so, V3{std::floor(x + 0.5), std::floor(y + 0.5), 0}, g.make, g.paint, g.id, look);
        else sack(S, so, V3{std::floor(x + 0.5), std::floor(y + 0.5), g.level * c}, g.id, look);
    }
    finish(so, 0);
}

int goods_height(const Scale& S, const Building& b) { return static_cast<int>(crate_side(S)) * std::clamp(b.storeys + 1, 1, 3) + static_cast<int>(std::ceil(S.d(16.0))); }

// The tops of the barrels of a pile, where nothing stands on them: plain ellipses.
std::vector<Round> goods_rounds(const Scale& S, const Building& b, int) {
    std::vector<Round> out;
    const Projection V = object_view(S, b);
    for (const Good& g : plan_goods(b))
        if (g.what == 1) out.push_back(barrel_top(S, V, std::floor(g.x * S.T + 0.5), std::floor((g.y - b.h) * S.T + 0.5), g.make));
    return out;
}

}  // namespace

// ================================================================ kinds ==

const ObjectDef& crate_def() {
    static const ObjectDef def = {
        {"crate", 1, 1, 1, 1, 1, 1, 96, "a crate of 0.8 m, of boards with battens or bound with iron, one to three stacked"},
        {{{"make", {"boards", "iron"}}, &Building::wall}, {{"stack", {"1", "2", "3"}}, &Building::storeys}},
        settle_crate,
        draw_crate,
        crate_height,
        still,
        nullptr,
        nullptr,
    };
    return def;
}

const ObjectDef& barrel_def() {
    static const ObjectDef def = {
        {"barrel", 1, 1, 1, 1, 1, 1, 96, "barrels 0.6 m across and 0.9 m high, of staves with hoops or an iron drum, one or two to a tile"},
        {{{"make", {"staves", "drum"}}, &Building::wall}, {{"count", {"1", "2"}}, &Building::storeys}, {{"paint", {"green", "blue", "red", "ochre"}}, &Building::paint}},
        settle_barrel,
        draw_barrel,
        barrel_height,
        still,
        barrel_rounds,
        nullptr,
    };
    return def;
}

const ObjectDef& lamp_def() {
    static const ObjectDef def = {
        {"lamp", 1, 1, 1, 1, 1, 1, 96, "a street lamp 2.8 m high: a lantern on an iron post, or an electric lamp; lit at dusk"},
        {{{"make", {"lantern", "electric"}}, &Building::wall}},
        settle_lamp,
        draw_lamp,
        lamp_height,
        lamp_moves,
        lamp_rounds,
        nullptr,
    };
    return def;
}

const ObjectDef& sign_def() {
    static const ObjectDef def = {
        {"sign", 1, 1, 1, 1, 2, 1, 96, "a board on one post (1 x 1) or two (2 x 1) showing an arrow, bars or nothing"},
        {{{"shows", {"arrow", "bars", "blank"}}, &Building::shape}, {{"points", {"east", "west"}}, &Building::roof}, {{"paint", {"green", "blue", "red", "ochre"}}, &Building::paint}},
        settle_sign,
        draw_sign,
        sign_height,
        still,
        nullptr,
        nullptr,
    };
    return def;
}

const ObjectDef& goods_def() {
    static const ObjectDef def = {
        {"goods", 3, 1, 1, 1, 3, 1, 96, "crates, barrels and sacks stacked up to three high on the back row, two before it, laid out by Eden growth from the back"},
        {{{"high", {"1", "2", "3"}}, &Building::storeys}},
        settle_goods,
        draw_goods,
        goods_height,
        still,
        goods_rounds,
        nullptr,
    };
    return def;
}

}  // namespace spritegen::tiles::building_detail
