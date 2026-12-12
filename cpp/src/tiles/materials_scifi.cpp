// Tile generator: sci-fi surfaces in full colour. The plating of a hull, and
// a deck with loops of light that run as circuits of Wireworld.
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/tiles/draw.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

namespace {
Ink ink_of(int ramp, int tone, int kind) { return Ink{static_cast<uint8_t>(ramp), Canvas::moved(tone, 0), static_cast<uint8_t>(kind)}; }
}  // namespace

// ================================================================== hull ==
//
// The plating of a hull. Each cell of the lattice (a tile, centred on a
// corner of the map) is cut into panels, one cut at a time, in halves or at a
// quarter, down to eight pixels; the cell's own number says which cuts. A
// panel stands a little proud: lit along its top and left edges, dark along
// the others, so that the seam between two panels is the dark edge of one.
// Plating to walk on is mostly plain: a panel in six has a vent, a recessed
// plate, a grille or bolts. The housing of a machine is darker and busy:
// every other panel has one of those, hazard stripes, or a strip of light.
// On an old hull the seams are grimy, there are scorch marks, and scratches
// catch the light. From the front it is a wall of upright panels in shade.

namespace hull {
enum Ramps { kHull, kDarker, kHazard, kLight, kSoot };
enum Kinds : uint8_t { kSeam = 0, kPanel = 1 };
const char* const kDesigns[] = {"plating", "the housing of a machine"};
constexpr int kDesignCount = 2;

struct Panel {
    int x0, y0, x1, y1;  // in its cell
    uint64_t id;
};

// The panel of a cell (of T x T pixels) that (lx, ly) lies on: cut down to a
// quarter of the cell at most.
Panel panel_at(uint64_t cell, int lx, int ly, int T = 32) {
    int x0 = 0, y0 = 0, x1 = T, y1 = T;
    uint64_t bits = cell;
    for (int depth = 0; depth < 3; ++depth) {
        const int w = x1 - x0, h = y1 - y0;
        const int choice = static_cast<int>(bits % 5);
        bits /= 5;
        if (choice <= (depth == 0 ? 0 : 1)) break;  // whole: a cell in five, and two panels in five of those cut
        const bool across = w > h || (w == h && (bits & 1));
        bits >>= 1;
        const int len = across ? w : h;
        if (len < T / 2) break;
        const int cut = choice <= 2 ? len / 2 : (choice == 3 ? len / 4 : len * 3 / 4);
        if (across) (lx < x0 + cut ? x1 : x0) = x0 + cut;
        else (ly < y0 + cut ? y1 : y0) = y0 + cut;
    }
    return Panel{x0, y0, x1, y1, mix64(cell ^ static_cast<uint64_t>(x0 * 131 + y0 * 7 + x1 * 17 + y1))};
}
}  // namespace hull

const int kHullDesigns = hull::kDesignCount;

std::string hull_design(int design) { return hull::kDesigns[((design % hull::kDesignCount) + hull::kDesignCount) % hull::kDesignCount]; }

Inks hull_inks(const Tint& t) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::metal, 0.760, 0.010, 250 + j, 0.75));
        k.add(ramp_of(t, Stuff::metal, 0.660, 0.014, 245 + j, 0.75));
        k.add(ramp_of(t, Stuff::dye, 0.740, 0.135, 78));     // hazard yellow
        k.add(ramp_of(t, Stuff::glow, 0.780, 0.100, 205));   // a cyan light
    } else {
        k.add(ramp_of(t, Stuff::metal, 0.440, 0.018, 240 + j, 0.85));
        k.add(ramp_of(t, Stuff::metal, 0.380, 0.020, 250 + j, 0.85));
        k.add(ramp_of(t, Stuff::dye, 0.620, 0.150, 40));     // hazard orange
        k.add(ramp_of(t, Stuff::glow, 0.680, 0.160, 25));    // a red-orange light
    }
    k.add(ramp_of(t, Stuff::gloom, 0.300, 0.020, 50, 0.8));  // soot
    return k;
}

Canvas draw_hull(Layout& L, const Where& where) {
    using namespace hull;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const int weather = where.front ? 0 : std::clamp(where.weather, 0, 2);
    const bool housing = where.design % static_cast<uint64_t>(kDesignCount) == 1;
    Grid grime, scorch;
    if (weather > 0) {
        const LifeRule anneal = life_rule("B4678/S35678");
        grime = L.blobs(1, anneal, 0.5, 30);
        if (weather == 2) {
            scorch = L.blobs(2, anneal, 0.36, 30);
            const Grid few = L.blobs(3, anneal, 0.5, 30);
            for (std::size_t i = 0; i < scorch.v.size(); ++i) scorch.v[i] = scorch.v[i] && few.v[i] && grime.v[i];
        }
    }
    const Grid fleck = L.noise(4);
    Canvas c(w, h, ink_of(kHull, kMidTone, kPanel), L.wrap());
    const Scale S = L.scale();
    const int T = S.T;
    if (where.front) {
        // A wall of upright panels, eight pixels wide (a quarter of a tile),
        // in the shade: a lit trim along the top of a face nine pixels high
        // (as high as raised ground stands at the size), a dark kick plate
        // along its foot, a strip of light in one panel in five.
        const int top = T / 2 - S.pick(2, 3, 5), kick = T / 2 + T / 8 - S.pick(1, 2, 2), pw = T / 4;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const CornerCell p = corner_cell(L, x, y);
                const int fy = ((y + L.oy()) % T + T) % T;
                const int col = p.lx / pw, u = p.lx % pw;
                const uint64_t id = mix64(corner_cell_id(L, 3, x, y) + static_cast<uint64_t>(col));
                int ramp = kDarker, tone = 4, kind = kPanel;
                if (fy == top) ramp = kHull, tone = 7;                      // the trim
                else if (fy == top + 1 && !S.small()) ramp = kHull, tone = 5;
                else if (fy >= kick) tone = fy == kick ? 2 : 3;             // the kick plate
                else if (u == pw - 1) tone = 2, kind = kSeam;               // the seam between two panels
                else if (u == 0) tone = 5;
                else if (id % 5 == 0 && u == pw / 2 - 1 && fy >= top + S.pick(1, 2, 3) && fy < kick - 1) ramp = kLight, tone = 7;
                c.set(x, y, ink_of(ramp, tone, kind));
            }
        return c;
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const CornerCell p = corner_cell(L, x, y);
            const Panel q = panel_at(corner_cell_id(L, 3, x, y), p.lx, p.ly, T);
            const int u = p.lx - q.x0, v = p.ly - q.y0, pw = q.x1 - q.x0, ph = q.y1 - q.y0;
            // the feature of the panel: plating has four kinds, a panel in six; the housing six, every other panel
            const int feature = housing ? static_cast<int>((q.id >> 8) % 12) : (((q.id >> 8) % 6 == 0) ? static_cast<int>((q.id >> 16) % 4) : 9);
            int ramp = housing ? ((q.id % 4) == 0 ? kHull : kDarker) : ((q.id % 6) == 0 ? kDarker : kHull), tone = kMidTone, kind = kPanel;
            if (u == pw - 1 || v == ph - 1) {
                tone = 2, kind = kSeam;
            } else if (u == 0 || v == 0) {
                tone = 7;
            } else if (u == pw - 2 || v == ph - 2) {
                tone = 4;
            } else {
                const int iu = u - 1, iv = v - 1, iw = pw - 3, ih = ph - 3;  // the face inside the edges
                if (feature == 0 && pw >= 12 && ph >= 8) {
                    // a vent: slots across the panel, three rows apart
                    if (iu >= 2 && iu < iw - 2 && iv >= 2 && iv < ih - 1) tone = (iv - 2) % 3 == 0 ? 2 : ((iv - 2) % 3 == 1 ? 6 : 5);
                } else if (feature == 1 && pw >= 12 && ph >= 12) {
                    // a recessed plate: its edges the other way round
                    if (iu >= 2 && iv >= 2 && iu < iw - 2 && iv < ih - 2) tone = iu == 2 || iv == 2 ? 3 : (iu == iw - 3 || iv == ih - 3 ? 6 : 4);
                } else if (feature == 2 && pw >= 8 && ph >= 8) {
                    // a grille: a pin hole every other pixel
                    if (iu >= 1 && iv >= 1 && iu < iw - 1 && iv < ih - 1 && iu % 2 == 1 && iv % 2 == 1) tone = 3;
                } else if (feature == 3 && !housing) {
                    // bolts at the corners of the face
                    const bool cu = iu == 1 || iu == iw - 2, cv = iv == 1 || iv == ih - 2;
                    if (cu && cv) tone = 7;
                    else if ((iu == 2 || iu == iw - 1) && (iv == 2 || iv == ih - 1)) tone = 3;
                } else if (feature == 3 && (pw >= 16 || ph >= 16)) {
                    // hazard stripes along one end
                    const bool along_x = pw >= ph;
                    const int d = along_x ? iv : iu, end = along_x ? ih : iw;
                    if (d >= end - 4 && d < end - 1) {
                        const bool stripe = (iu + iv) % 6 < 3;
                        ramp = stripe ? kHazard : kDarker;
                        tone = stripe ? 5 : 3;
                    }
                } else if (feature == 4 && (pw >= 16 || ph >= 16)) {
                    // a strip of light down the middle, in a slot
                    const bool along_x = pw >= ph;
                    const int d = along_x ? iv : iu, mid = (along_x ? ih : iw) / 2;
                    const int a = along_x ? iu : iv, len = along_x ? iw : ih;
                    if (a >= 2 && a < len - 2) {
                        if (d == mid) ramp = kLight, tone = 7;
                        else if (d == mid - 1 || d == mid + 1) tone = 3;
                    }
                } else if (feature == 5) {
                    // bolts at the corners of the face
                    const bool cu = iu == 1 || iu == iw - 2, cv = iv == 1 || iv == ih - 2;
                    if (cu && cv) tone = 7;
                    else if ((iu == 2 || iu == iw - 1) && (iv == 2 || iv == ih - 1)) tone = 3;
                }
            }
            if (weather > 0 && ramp != kLight) {
                // grime: in the seams and along the dark edges, where it gathers
                if (at(grime, x, y) && (kind == kSeam || u == pw - 2 || v == ph - 2)) tone -= 1;
                // scorch marks: a dark core and a ring round it
                if (weather == 2 && at(scorch, x, y)) {
                    const bool rim = !at(scorch, x - 1, y) || !at(scorch, x + 1, y) || !at(scorch, x, y - 1) || !at(scorch, x, y + 1);
                    ramp = kSoot;
                    tone = rim ? 5 : 3 + (at(fleck, x, y) < 60 ? 1 : 0);
                }
                // scratches on old plating: short strokes that catch the light
                if (weather == 2 && kind == kPanel && ramp != kSoot && at(fleck, x, y) > 252 && at(fleck, x - 1, y - 1) > 160) tone = 7;
            }
            c.set(x, y, ink_of(ramp, tone, kind));
        }
    return c;
}

// ================================================================== deck ==
//
// The deck of a ship or a station: dark plates of half a tile. On some of
// them a loop of lights is set into the plate, and on some cells a larger
// loop runs round the whole of it. A loop is a circuit of Wireworld: a wire
// with its corners cut off, along which electrons run (see wire_loop), one
// every eight cells, so that the deck comes round in eight frames. The head
// of an electron is bright, its tail dimmer; the rest of the wire is dark
// glass. Other plates have a vent or a grille. Old decks are grimy.

namespace deck {
enum Ramps { kDeck, kLight, kGlass, kGrime };
enum Kinds : uint8_t { kSeam = 0, kPlate = 1, kLamp = 2 };
const int kFrames = 8;

// Draws a loop of side `side` with its top-left corner at (x, y), at frame
// `frame`. The head of an electron throws a glow on the plate beside it.
void lights(Canvas& c, int x, int y, int side, int frame) {
    const Grid g = wire_loop(side, frame);
    for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i) {
            const uint8_t v = g.get(i, j);
            if (v == kWireEmpty) continue;
            c.set(x + i, y + j, v == kWireHead ? ink_of(kLight, 8, kLamp) : (v == kWireTail ? ink_of(kLight, 5, kLamp) : ink_of(kGlass, 3, kLamp)));
            if (v != kWireHead) continue;
            static const int kAround[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& d : kAround)
                if (g.open(i + d[0], j + d[1]) == kWireEmpty) c.set(x + i + d[0], y + j + d[1], ink_of(kLight, 3, kLamp));
        }
}
}  // namespace deck

Inks deck_inks(const Tint& t) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::metal, 0.360, 0.018, 250 + j, 0.8));
        k.add(ramp_of(t, Stuff::glow, 0.800, 0.110, 195));   // cyan
        k.add(ramp_of(t, Stuff::dye, 0.380, 0.040, 215, 0.8));
    } else {
        k.add(ramp_of(t, Stuff::metal, 0.320, 0.020, 285 + j, 0.8));
        k.add(ramp_of(t, Stuff::glow, 0.720, 0.150, 330));   // magenta
        k.add(ramp_of(t, Stuff::dye, 0.340, 0.050, 300, 0.8));
    }
    k.add(ramp_of(t, Stuff::gloom, 0.240, 0.020, 50, 0.8));  // grime
    return k;
}

Canvas draw_deck(Layout& L, const Where& where) {
    using namespace deck;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const int frame = ((where.frame % kFrames) + kFrames) % kFrames;
    const int weather = where.front ? 0 : std::clamp(where.weather, 0, 2);
    Grid grime;
    if (weather > 0) {
        grime = L.blobs(1, life_rule("B4678/S35678"), weather == 1 ? 0.40 : 0.46, 30);
        const Grid patches = L.blobs(2, life_rule("B4678/S35678"), 0.5, 30);
        for (std::size_t i = 0; i < grime.v.size(); ++i) grime.v[i] = grime.v[i] && patches.v[i];
    }
    Canvas c(w, h, ink_of(kDeck, kMidTone, kPlate), L.wrap());
    // (Plates of half a tile at every size; their bolts, vents and grilles in proportion.)
    const Scale S = L.scale();
    const int T = S.T, P = T / 2, a = S.pick(1, 2, 2), b = P - 1 - a;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const CornerCell p = corner_cell(L, x, y);
            const int px = p.lx % P, py = p.ly % P;  // in the plate
            const uint64_t id = corner_cell_id(L, 5, x, y);
            const uint64_t plate = mix64(id + static_cast<uint64_t>((p.lx / P) + 2 * (p.ly / P)));
            // one plate in five a shade darker, one in seven a shade lighter
            int tone = kMidTone + ((plate >> 8) % 5 == 0 ? -1 : ((plate >> 8) % 7 == 0 ? 1 : 0)), kind = kPlate, ramp = kDeck;
            if (px == P - 1 || py == P - 1) {
                tone = 3, kind = kSeam;
            } else if (px == 0 || py == 0) {
                tone = 6;
            } else {
                const int feature = static_cast<int>(plate % 8);
                const bool bolt = (px == a || px == b) && (py == a || py == b);
                const bool under = (px == a + 1 || px == b + 1) && (py == a + 1 || py == b + 1);
                if (feature == 1 && px >= a + 1 && px <= b - 1 && py >= a + 1 && py <= b - 1) {
                    tone = (py - a - 1) % 3 == 0 ? 2 : ((py - a - 1) % 3 == 1 ? 6 : 5);  // a vent
                } else if (feature == 2 && px >= a && px <= b && py >= a && py <= b && px % 2 == 1 && py % 2 == 1) {
                    tone = 3;  // a grille
                } else if (feature >= 3 && bolt) {
                    tone = 7;  // bolts at its corners
                } else if (feature >= 3 && under) {
                    tone = 2;
                }
            }
            if (weather > 0 && at(grime, x, y) && kind != kSeam) ramp = kGrime, tone = std::min(tone, 5);
            c.set(x, y, ink_of(ramp, tone, kind));
        }
    // The loops of lights: on a plate (side 10), or round a whole cell (side
    // 26); on smaller tiles as far in from their edges. A loop of any of
    // these sides carries a whole number of electrons, eight cells apart.
    // (A loop may begin outside the layout and reach into it.)
    const int from = L.wrap() ? 0 : -T;
    for (int y = from; y < h - from; ++y)
        for (int x = from; x < w - from; ++x) {
            const CornerCell p = corner_cell(L, x, y);
            if (p.lx % P != 0 || p.ly % P != 0) continue;
            const uint64_t id = corner_cell_id(L, 5, x, y);
            if (p.lx == 0 && p.ly == 0 && (id >> 20) % 5 == 0) {
                lights(c, x + 3, y + 3, T - 6, frame);
                continue;
            }
            const uint64_t plate = mix64(id + static_cast<uint64_t>((p.lx / P) + 2 * (p.ly / P)));
            if (plate % 10 == 0 && (id >> 20) % 5 != 0) lights(c, x + S.pick(2, 3, 3), y + S.pick(2, 3, 3), S.pick(4, 6, 10), frame);
        }
    return c;
}

}  // namespace spritegen::tiles
