// Tile generator: things of records (see craft.hpp): how a record is planned
// and built of solids and dressed, the hard limits measured on what is drawn,
// and the registry by which a thing is a kind of object. The parts that are
// not boxes, drums and turnings (wheels, basins, horns, crystals, coils,
// nets, sails, plates, piles, flames, orbs, dishes, desks) and what is light
// over a thing are in objects_things_parts.cpp.
//
// A thing is designed whole for its ground. Its stacks stand where its record
// says (at their places, or where the layout of its group puts them); the
// first stands in the middle across and, as the hand-made lamp does, half way
// down the front half of its ground (further back if it is too deep for
// that). Lengths of a record are metres; here they become pixels of the tile
// size at hand, and every part is snapped to whole pixels so that it is crisp
// at each size: a width to an even number of pixels (so that it is its own
// mirror image about the axis) or, below a pixel and a half, to one pixel; a
// height to a whole number of rows, one at least. So nothing is thinner than
// a pixel.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/flora.hpp"
#include "things_internal.hpp"

namespace spritegen::tiles {

namespace building_detail {

int thing_cell(double v) { return static_cast<int>(std::floor(v)); }

const int kThingFlicker[kSmokeFrames] = {0, 0, 1, 0, 0, -1, 0, 0};
const int kThingHum[kSmokeFrames] = {0, 0, 0, 0, 1, 0, 0, 0};

namespace {

int cell(double v) { return thing_cell(v); }

// The pulse of a light in the loop: up and down once (or `speed` times), in whole tones.
const int kPulse[kSmokeFrames] = {0, 1, 1, 0, 0, -1, -1, 0};

}  // namespace

// ------------------------------------------------------------ materials --

uint8_t paint_ink(std::string_view name) {
    if (name == "green") return kGreen;
    if (name == "blue") return kBlue;
    if (name == "red") return kRed;
    if (name == "white") return kWhite;
    if (name == "black") return kSoot;
    if (name == "straw") return kSack;
    return kOchre;
}

uint8_t light_ink(std::string_view name) {
    if (name == "bulb") return kBulb;
    if (name == "cyan") return kCyan;
    if (name == "amber") return kAmber;
    if (name == "lime") return kLime;
    if (name == "crimson") return kCrimson;
    return kLamp;
}

bool glows(uint8_t ramp) { return ramp == kLamp || ramp == kBulb || ramp == kCyan || ramp == kAmber || ramp == kLime || ramp == kCrimson; }

namespace {

// A colour of the biome by its name: its ramp, and how it is laid (0 plain, 1 in courses, 2 in rows, 3 woven).
bool colour_of(std::string_view of, uint8_t& ramp, int& texture) {
    static const struct {
        const char* name;
        uint8_t ramp;
        int texture;
    } kColour[] = {{"plaster", kPlaster, 0}, {"brick", kBrick, 1},    {"slate", kSlate, 2}, {"thatch", kThatch, 3}, {"leaf", kLeaf, 0},       {"bloom", kBloom, 0},
                   {"moss", kMoss, 0},       {"snow", kSnow, 0},      {"ice", kIce, 0},     {"tin", kTin, 2},       {"rust", kRust, 0},       {"verdigris", kVerdigris, 0},
                   {"soot", kSoot, 0},       {"hull", kHull, 2},      {"hazard", kHazard, 0}, {"sack", kSack, 3},   {"sky", kSky, 0},         {"steel", kSteel, 0},
                   {"bone", kWhite, 0},      {"water", kThingWater, 0}};
    for (const auto& c : kColour)
        if (of == c.name) {
            ramp = c.ramp, texture = c.texture;
            return true;
        }
    return false;
}

}  // namespace

Stuff stuff_of(std::string_view of, const ObjectRecord& r) {
    const std::vector<const char*>& names = thing_materials();
    for (std::size_t k = 0; k < names.size(); ++k)
        if (of == names[k]) return Stuff{static_cast<int>(k), paint_ink(r.paint), 0};
    if (of == "paint") return Stuff{coat, paint_ink(r.paint), 0};
    if (of == "trim") return Stuff{coat, paint_ink(r.trim), 0};
    uint8_t ramp = kOchre;
    int texture = 0;
    if (colour_of(of, ramp, texture)) return Stuff{coat, ramp, texture};
    return Stuff{coat, paint_ink(of), 0};
}

uint8_t liquid_ink(std::string_view of, const ObjectRecord& r) {
    if (of.empty() || of == "water") return kThingWater;
    for (const char* l : thing_lights())
        if (of == l) return light_ink(of);
    return stuff_of(of, r).ink;
}

// A material at a point of a part: fu across its front from its west edge and fv up from its foot, in pixels; on a top,
// fv is the rows of the screen down from its north edge. `round`: the side of a round part (f.u runs round it).
Paint material_at(const Env& E, const Stuff& m, const Surf& f, double fu, double fv, bool round, double fold_phase) {
    const Scale& S = E.S;
    const Look& look = E.look;
    const bool top = f.face == Face::top;
    const int u = cell(fu), v = cell(fv), band = f.band - (top ? 1 : 0);
    const int grain = S.small() ? 2 : 3;
    const uint64_t speck = hash3(E.id ^ 0x7e11ull, floor_div(u + 2048, grain), floor_div(v + 2048, grain));
    switch (m.material) {
        case boards: {
            const uint8_t wood = wood_of(look);
            const int board = S.pick(3, 4, 5);
            if (top) return Paint{wood, band - (floor_mod(u, board) == board - 1 ? 2 : 0)};
            if (floor_mod(v, board) == board - 1) return Paint{wood, band - 2};
            return Paint{wood, band - (hash3(E.id, 7, floor_div(v + 2048, board)) % (look.weather >= 1 ? 3 : 5) == 0 ? 1 : 0)};
        }
        case staves: {
            const uint8_t wood = wood_of(look);
            const int stave = S.pick(3, 4, 5);
            if (top) return Paint{wood, band - (floor_mod(v, stave) == stave - 1 ? 1 : 0)};
            return Paint{wood, band - (floor_mod(cell(round ? f.u : fu) + 2048, stave) == 0 ? 1 : 0)};
        }
        case wicker: {
            if (top) return Paint{kThatch, band - ((u + v) & 1)};
            const int rh = S.pick(1, 1, 2), row = floor_div(v + 2048, rh);
            const bool over = floor_mod(u + (floor_mod(row, 2) ? 2 : 0), 4) < 2;
            if (look.weather >= 2 && speck % 6 == 0) return Paint{kThatchDark, band - 1};
            return Paint{kThatch, band - (over ? 0 : 1)};
        }
        case clay: {
            int tone = band;
            if (!top && sheen(f.n) > 0.975) tone = std::max(tone + 2, 7);
            if (look.weather >= 1 && speck % (look.weather >= 2 ? 11 : 29) == 0) return Paint{kClayDark, tone - 1};
            return Paint{kClay, tone};
        }
        case stone: {
            if (top && look.weather >= 2 && speck % 3 == 0) return Paint{kMoss, 5};
            if (!top && look.weather >= 1 && fv < S.d(look.weather >= 2 ? 5.0 : 2.5) && speck % 2 == 0) return Paint{kGrime, 4};
            return Paint{kStone, band - (!S.small() && speck % 9 == 0 ? 1 : 0)};
        }
        case masonry: {
            const int c = S.pick(3, 4, 5), row = floor_div(v + 2048, c);
            if (top) return (look.weather >= 2 && speck % 4 == 0) ? Paint{kMoss, 5} : Paint{kStonePale, band};
            const int uu = u + 2048 + (floor_mod(row, 2) ? c : 0);
            if (floor_mod(v + 2048, c) == 0 || floor_mod(uu, 2 * c) == 0) return Paint{kStone, band - 2};
            const uint64_t h = hash3(E.id | 1, row, floor_div(uu, 2 * c)) % 5;
            return Paint{h == 0 ? static_cast<uint8_t>(kStonePale) : h == 1 ? static_cast<uint8_t>(kStoneWarm) : static_cast<uint8_t>(kStone), band};
        }
        case iron: {
            Surf g = f;
            g.band = band;
            return metal_at(Metal::iron, g, E.id, look);
        }
        case plates: {
            const int pw = S.pick(4, 6, 8), row = floor_div(v + 2048, pw);
            if (top) return Paint{kPlate, band};
            const int uu = u + 2048 + (floor_mod(row, 2) ? pw / 2 : 0);
            if (floor_mod(v + 2048, pw) == 0 || floor_mod(uu, pw) == 0) return Paint{kPlate, band - 2};
            if (!S.small() && floor_mod(v + 2048, pw) == 1 && floor_mod(uu, 2) == 1) return Paint{kPlate, band + 2};  // rivets along a seam
            if (look.weather >= 1 && speck % (look.weather >= 2 ? 5 : 14) == 0) return Paint{kRust, band - 1};
            return Paint{kPlate, band};
        }
        case copper:
        case brass: {
            Surf g = f;
            g.band = band;
            return metal_at(m.material == copper ? Metal::copper : Metal::brass, g, E.id, look);
        }
        case glass:
            // it shows the sky, pale, in two tones: lighter toward the light
            return Paint{kSky, top || f.band >= 6 ? 7 : 5};
        case cloth: {
            // folds: soft bands across it, a tone up and a tone down, that move with the cloth where it waves
            const int fold = S.pick(4, 5, 7);
            int tone = band;
            if (!top) {
                const int at = floor_mod(cell(fu + fold_phase) + 4096, fold);
                tone += at == 0 ? 1 : (at == fold / 2 ? -1 : 0);
                if (S.T > 16 && at == fold / 2 + 1) tone -= 1;
            }
            if (look.weather >= 2 && speck % 7 == 0) tone += 1;  // faded
            return Paint{m.ink, tone};
        }
        default: {
            // a paint, or a colour of the biome: plain, in courses (brick), in rows (slate, tin, plating), woven (thatch, sack)
            if (m.texture == 1 && !top) {
                const int c = S.pick(2, 3, 4), row = floor_div(v + 2048, c);
                const int uu = u + 2048 + (floor_mod(row, 2) ? c : 0);
                if (floor_mod(v + 2048, c) == 0 || floor_mod(uu, 2 * c) == 0) return Paint{m.ink, band - 2};
            } else if (m.texture == 2) {
                const int c = S.pick(3, 4, 5);
                if (floor_mod((top ? u : v) + 2048, c) == 0) return Paint{m.ink, band - 1};
            } else if (m.texture == 3) {
                const int rh = S.pick(1, 1, 2), row = floor_div(v + 2048, rh);
                if (floor_mod(u + (floor_mod(row, 2) ? 2 : 0), 4) >= 2) return Paint{m.ink, band - 1};
            }
            return Paint{m.ink, band};
        }
    }
}

namespace {

// Whether a coat of that ink is lost on a part of that stuff: paint of the colour of what it is painted on.
bool lost_on(const Stuff& part, uint8_t ink) {
    switch (part.material) {
        case boards:
        case staves:
            return ink == kSack;
        case wicker:
            return ink == kSack || ink == kOchre;
        case clay:
            return ink == kRed;
        case iron:
        case plates:
            return ink == kSoot;
        case brass:
            return ink == kOchre || ink == kSack;
        case cloth:
        case coat:
            return ink == part.ink;
        default:
            return false;
    }
}

}  // namespace

// The dress of a part at a point: its stuff. A coat that would be lost on the part is cut into it instead, two tones
// darker, so that a band, a frieze or a mark shows whatever the paints of a thing are.
Paint dress_at(const Env& E, const Stuff& of, const Stuff& part, const Surf& f, double fu, double fv, bool round) {
    Paint p = material_at(E, of, f, fu, fv, round);
    if (of.material == coat && lost_on(part, of.ink)) p.tone = std::max(0, p.tone - 2);
    return p;
}

// ------------------------------------------------------------- automata --

// `rows` generations of an elementary automaton on n cells round a ring, from the generation `from` on: row by row, n
// cells to a row. Its start: the bits of `start`, laid from the middle outward to both sides (so that the row is its
// own mirror image, and stays so under a rule that treats left and right alike), or, `free`, from the west on.
Cells automaton(int n, int rule, int start, bool free, int from, int rows) {
    auto out = std::make_shared<std::vector<uint8_t>>();
    if (n <= 0 || rows <= 0) return out;
    std::vector<uint8_t> a(static_cast<std::size_t>(n), 0);
    for (int i = 0; i < n; ++i) {
        const int d = free ? i : (i >= n / 2 ? i - n / 2 : (n - 1) / 2 - i);
        a[static_cast<std::size_t>(i)] = static_cast<uint8_t>((start >> (d % 16)) & 1);
    }
    // (a row that says nothing, with every cell alive or none, is no start and no pattern: the start is then one cell
    // in the middle, and a generation that says nothing is followed by the start again, so that a pattern never dies out
    // nor fills its field)
    const auto says = [n](const std::vector<uint8_t>& row) {
        int live = 0;
        for (const uint8_t v : row) live += v;
        return live > 0 && (live < n || n == 1);
    };
    if (!says(a)) {
        std::fill(a.begin(), a.end(), static_cast<uint8_t>(0));
        a[static_cast<std::size_t>(free ? 0 : n / 2)] = 1;
        if (!free && n % 2 == 0) a[static_cast<std::size_t>(n / 2 - 1)] = 1;
        if (!says(a)) a.assign(a.size(), 0), a[0] = 1;
    }
    const std::vector<uint8_t> first = a;
    for (int g = 0; g < from + rows; ++g) {
        if (g >= from) out->insert(out->end(), a.begin(), a.end());
        std::vector<uint8_t> b(a.size());
        for (int i = 0; i < n; ++i) {
            const int l = a[static_cast<std::size_t>((i + n - 1) % n)], c = a[static_cast<std::size_t>(i)], r = a[static_cast<std::size_t>((i + 1) % n)];
            b[static_cast<std::size_t>(i)] = static_cast<uint8_t>((rule >> (l * 4 + c * 2 + r)) & 1);
        }
        if (!says(b)) b = first;
        a.swap(b);
    }
    return out;
}

Cells field(int n, int m, int born, int survive, int states, int steps, int start, bool free) {
    auto out = std::make_shared<std::vector<uint8_t>>(static_cast<std::size_t>(std::max(0, n * m)), 0);
    if (n <= 0 || m <= 0) return out;
    const int half = free ? n : (n + 1) / 2;
    std::vector<int> g(static_cast<std::size_t>(n * m), 0);
    const int k = states >= 3 ? states : 2;
    // the start: a value for each cell of the western half (all of it, free), from the bits of the start
    for (int y = 0; y < m; ++y)
        for (int x = 0; x < half; ++x) {
            const int v = static_cast<int>(hash3(static_cast<uint64_t>(start) * 0x9E37ull + 11, x, y) % static_cast<uint64_t>(k == 2 ? 100 : k));
            const int value = k == 2 ? (v < 42 ? 1 : 0) : v;
            g[static_cast<std::size_t>(y * n + x)] = value;
            if (!free) g[static_cast<std::size_t>(y * n + (n - 1 - x))] = value;
        }
    const auto at = [&](const std::vector<int>& a, int x, int y) { return a[static_cast<std::size_t>(floor_mod(y, m) * n + floor_mod(x, n))]; };
    for (int s = 0; s < steps; ++s) {
        std::vector<int> b = g;
        for (int y = 0; y < m; ++y)
            for (int x = 0; x < n; ++x) {
                const int c = at(g, x, y);
                if (k == 2) {
                    int live = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (dx || dy) live += at(g, x + dx, y + dy);
                    b[static_cast<std::size_t>(y * n + x)] = c ? ((survive >> live) & 1) : ((born >> live) & 1);
                } else {
                    // a cyclic automaton: a cell moves on a state where a neighbour has it already
                    const int next = (c + 1) % k;
                    bool moves = false;
                    for (int dy = -1; dy <= 1 && !moves; ++dy)
                        for (int dx = -1; dx <= 1 && !moves; ++dx)
                            if ((dx || dy) && at(g, x + dx, y + dy) == next) moves = true;
                    b[static_cast<std::size_t>(y * n + x)] = moves ? next : c;
                }
            }
        // (a step that would leave nothing alive or everything alive is not taken)
        int live = 0;
        for (const int v : b) live += k == 2 ? v : (v < k / 2 ? 1 : 0);
        if (live == 0 || live == n * m) break;
        g.swap(b);
    }
    int live = 0;
    for (std::size_t i = 0; i < g.size(); ++i) {
        (*out)[i] = static_cast<uint8_t>(k == 2 ? g[i] : (g[i] < k / 2 ? 1 : 0));
        live += (*out)[i];
    }
    if (live == 0) (*out)[static_cast<std::size_t>((m / 2) * n + n / 2)] = 1;
    if (live == n * m && n * m > 1) (*out)[0] = 0, (*out)[static_cast<std::size_t>(n * m - 1)] = 0;
    return out;
}

// ---------------------------------------------------------------- paint --

Paint glow_at(const Env& E, uint8_t ink, int kind, const Surf& f, double rel, int moves, int speed) {
    if (!E.look.dusk) {
        // by day: glass shows the sky; a slot, a band and embers are dim (a light that pulses pulses by day too)
        if (kind == 2 || kind == 3) return Paint{kSky, f.band >= 6 || rel > 0.6 ? 7 : 5};
        const int beat = moves == 2 ? kPulse[(E.look.frame * speed) % kSmokeFrames] : 0;
        return Paint{ink, 5 + beat};
    }
    int move = ink == kLamp ? kThingFlicker[E.look.frame] : ink == kBulb ? kThingHum[E.look.frame] : 0;
    if (moves == 1) move = kThingFlicker[(E.look.frame * speed) % kSmokeFrames];
    if (moves == 2) move = kPulse[(E.look.frame * speed) % kSmokeFrames] - 1;
    return Paint{ink, std::clamp(7 + move - (rel < 1.0 / 3 && (kind == 2 || kind == 3) ? 1 : 0), 0, 8)};
}

namespace {

// Is the cell (col, row) of a field of n x rows live? (Outside it: not.)
bool live_at(const DressSet::Frieze& z, int col, int row) {
    if (col < 0 || col >= z.n || row < 0 || row >= z.rows) return false;
    return (*z.live)[static_cast<std::size_t>(row) * static_cast<std::size_t>(z.n) + static_cast<std::size_t>(col)] != 0;
}

// A cell of relief: what stands out is lit along its upper edge and dark along its lower one; what is cut in the other
// way round, and a tone darker within.
Paint relief_at(Paint p, int relief, bool up_edge, bool down_edge) {
    if (relief > 0) p.tone += up_edge ? 1 : (down_edge ? -2 : 0);
    else if (relief < 0) p.tone += up_edge ? -2 : (down_edge ? 1 : -1);
    return p;
}

// The screen of a console: rows of text as bars, a trace, a grid, drawn by rule 30.
bool screen_on(const DressSet::Screen& s, int u, int v, int W, int H) {
    if (s.kind == 0) {
        // lines of text: bars of the lengths a row of the automaton gives, a gap between the lines
        if (v % 2 == 1 || v == 0) return false;
        const int line = v / 2, col = u;
        if (col <= 0 || col >= W - 1) return false;
        return (*s.live)[static_cast<std::size_t>(line % s.rows) * static_cast<std::size_t>(s.cols) + static_cast<std::size_t>((col / 2) % s.cols)] != 0;
    }
    if (s.kind == 1) {
        // a trace across it: its height at each column from the cells of a row
        int high = 0;
        for (int k = 0; k < 4; ++k) high += (*s.live)[static_cast<std::size_t>(k % s.rows) * static_cast<std::size_t>(s.cols) + static_cast<std::size_t>((u + k) % s.cols)];
        return v == 1 + high * (H - 3) / 4;
    }
    // a grid of cells
    return u % 2 == 1 && v % 2 == 1 && (*s.live)[static_cast<std::size_t>((v / 2) % s.rows) * static_cast<std::size_t>(s.cols) + static_cast<std::size_t>((u / 2) % s.cols)] != 0;
}

}  // namespace

// The surface of a liquid: its colour a tone darker than what faces up, lit toward the north-west; rings that run out
// from its middle in the loop, if it ripples. A liquid that glows (a light's colour) glows.
Paint liquid_at(const PartSkin& P, const Surf& f, double ex, double ey) {
    const Env& E = P.E;
    const double rows = E.V.rows_back(ey), d = std::sqrt(ex * ex + 4 * rows * rows);
    int tone = 5;
    if (ex + 2 * rows < -0.45 * std::max(2.0, P.mouth)) tone = 6;  // the light on it, toward the north-west
    if (P.ripple > 0 && P.mouth >= 3) {
        const double period = std::max(3.0, P.mouth * 0.55), phase = static_cast<double>(E.look.frame * P.ripple) / kSmokeFrames * period;
        if (floor_mod(cell(d - phase) + 4096, cell(period)) == 0) tone += 1;
    }
    if (glows(P.liquid)) return Paint{P.liquid, E.look.dusk ? tone + 2 : tone};
    if (E.look.snowy && P.liquid == kThingWater) return Paint{kIce, tone + 1};
    (void)f;
    return Paint{P.liquid, tone};
}

Paint part_paint(const PartSkin& P, const Surf& f) {
    const Env& E = P.E;
    const Scale& S = E.S;
    const bool top = f.face == Face::top;
    const DressSet* D = P.lid ? nullptr : P.dress.get();
    const double turn = D ? D->turn : 0.0, fold = D ? D->fold : 0.0;
    const double fu = f.p.x - P.x0 + (P.round ? 0.0 : 0.0), fv = f.p.z - P.z0;
    // glass shows what is drawn behind it, a tone lighter; its rim and its highlight stay glass
    if (P.see_through && E.pic && !top && f.band < 7) {
        const Ink behind = E.pic->get(f.sx, f.sy);
        if (stands(behind.ramp) && behind.ramp != kSky) return Paint{behind.ramp, std::min(8, behind.tone + 1)};
    }
    if (f.face == Face::inside) {
        Paint in = material_at(E, P.of, f, fu, fv, true, fold);
        in.tone = std::min(in.tone, 3) - 1;
        return in;
    }
    if (D)
        for (const DressSet::Glow& g : D->glows)
            if (g.kind == 3) return glow_at(E, g.ink, 3, f, top ? 1.0 : fv / std::max(1.0, P.h), g.moves, g.speed);
    // a round part that turns: its dress and its material go round with it
    Surf g = f;
    if (P.round && turn != 0) g.u = f.u + turn;
    const double ru = P.round && turn != 0 ? fu + turn : fu;
    if (top) {
        const double ex = f.p.x - P.cx, ey = f.p.y - P.cy;
        const bool in_mouth = P.mouth > 0 && ex * ex + ey * ey < P.mouth * P.mouth;
        if (P.fire && (in_mouth || P.mouth <= 0)) {
            // embers: a bed of coals, mottled; by day mostly ash
            const uint64_t h = hash3(E.id ^ 0xf1ull, cell(ex) + 64, cell(E.V.rows_back(ey)) * 8 + (E.look.dusk ? E.look.frame / 2 : 0));
            if (!E.look.dusk) return h % 3 == 0 ? Paint{kCrimson, 5} : Paint{kSoot, 3};
            return h % 3 == 0 ? Paint{kLamp, 7} : Paint{kCrimson, 6 + static_cast<int>(h % 2)};
        }
        if (in_mouth && P.liquid) return liquid_at(P, f, ex, ey);
        if (in_mouth) {
            Paint in = material_at(E, P.of, f, fu, 0, false);
            in.tone = 2;
            return in;
        }
        if (E.look.snowy) return Paint{kSnow, 7};
        const double rows = E.V.rows_back(f.p.y - P.back);
        // what covers the top too: a pattern, a mark that says so
        if (D) {
            for (const DressSet::Mark& m : D->marks) {
                if (m.faces == 0 || m.kind != 2 || !m.live || m.c <= 0) continue;
                const int W = cell(P.w), H = std::max(1, cell(E.V.rows_back(2 * (P.cy - P.back))));
                const int side = m.c * m.n, gx = (W - side) / 2, gy = (H - side) / 2, u = cell(fu), v = cell(rows);
                if (u >= gx && u < gx + side && v >= gy && v < gy + side && (*m.live)[static_cast<std::size_t>((v - gy) / m.c * m.n + (u - gx) / m.c)])
                    return dress_at(E, m.of, P.of, f, fu, rows, P.round);
            }
            for (const DressSet::Frieze& z : D->patterns) {
                if (!z.top) continue;
                const int col = cell((fu - z.x0) / z.c), row = cell(rows / z.c);
                if (live_at(z, floor_mod(col, std::max(1, z.n)), floor_mod(row, std::max(1, z.rows)))) {
                    const Paint p = dress_at(E, z.of, P.of, f, fu, rows, P.round);
                    if (z.relief == 0) return p;
                    const bool up = !live_at(z, floor_mod(col, z.n), floor_mod(row - 1, z.rows)), down = !live_at(z, floor_mod(col, z.n), floor_mod(row + 1, z.rows));
                    return relief_at(p, z.relief, up && floor_mod(cell(rows), z.c) == 0, down && floor_mod(cell(rows), z.c) == z.c - 1);
                }
            }
        }
        Paint p = material_at(E, P.of, f, fu, rows, false);
        // the rim of a round top, lit
        if (P.rim >= 3 && P.of.material != glass && on_rim(E.V, ex, ey, P.rim, 1.0)) p.tone += 1;
        return p;
    }
    if (D) {
        for (const DressSet::Glow& gl : D->glows) {
            if (gl.kind == 4) continue;
            if (fv < gl.v0 || fv >= gl.v1) continue;
            if (gl.kind != 1 && (fu < gl.u0 || fu >= gl.u1)) continue;
            return glow_at(E, gl.ink, gl.kind, f, (fv - gl.v0) / std::max(1.0, gl.v1 - gl.v0), gl.moves, gl.speed);
        }
        // a screen, keys, a bank of lights, a gauge
        for (const DressSet::Screen& s : D->screens) {
            if (fu < s.u0 || fu >= s.u1 || fv < s.v0 || fv >= s.v1) continue;
            const int u = cell(fu - s.u0), v = cell(s.v1 - 1e-9 - fv), W = cell(s.u1 - s.u0), H = cell(s.v1 - s.v0);
            if (u == 0 || v == 0 || u == W - 1 || v == H - 1) return Paint{kSoot, 3};  // its frame
            const bool on = screen_on(s, u - 1, v - 1, W - 2, H - 2);
            const int dim = E.look.dusk ? 0 : 2;
            return on ? Paint{s.ink, 8 - dim} : Paint{s.ink, 3 - (E.look.dusk ? 0 : 1)};
        }
        for (const DressSet::Bank& b : D->banks) {
            if (fu < b.u0 || fu >= b.u1 || fv < b.v0 || fv >= b.v1) continue;
            const double cw = (b.u1 - b.u0) / b.cols, ch = (b.v1 - b.v0) / b.rows;
            const int col = std::clamp(cell((fu - b.u0) / cw), 0, b.cols - 1), row = std::clamp(cell((b.v1 - 1e-9 - fv) / ch), 0, b.rows - 1);
            const int iu = cell(fu - b.u0 - col * cw), iv = cell(b.v1 - 1e-9 - fv - row * ch);
            if (iu >= std::max(1, cell(cw) - 1) || iv >= std::max(1, cell(ch) - 1)) return Paint{kSoot, 2};  // between two lights
            // row k shows generation (frame + k) of the rule on a ring as wide as the bank: it scrolls a row a frame
            const Cells gens = automaton(b.cols, b.rule, static_cast<int>(b.bits & 0xffff) | 1, true, 0, kSmokeFrames + b.rows);
            const int gen = (E.look.frame + row) % (kSmokeFrames + b.rows);
            const bool on = (*gens)[static_cast<std::size_t>(gen) * static_cast<std::size_t>(b.cols) + static_cast<std::size_t>(col)] != 0;
            const int dim = E.look.dusk ? 0 : 2;
            return on ? Paint{b.ink, 8 - dim} : Paint{kSoot, 3};
        }
        for (const DressSet::Keys& k : D->keys) {
            if (fv < k.v0 || fv >= k.v1) continue;
            const int pitch = S.pick(2, 3, 3), u = cell(fu), v = cell(k.v1 - 1e-9 - fv);
            if (u < 1 || u >= cell(P.w) - 1 || floor_mod(u, pitch) == pitch - 1 || floor_mod(v, 2) == 1) break;
            const bool lit = hash3(E.id ^ 0x4e75ull, u / pitch, v / 2) % 5 == 0;
            if (lit) return Paint{k.ink, E.look.dusk ? 8 : 6};
            return Paint{kSoot, 4};
        }
        for (const DressSet::Gauge& gg : D->gauges) {
            const double du = fu - gg.u, dv = fv - gg.v, d2 = du * du + dv * dv;
            if (d2 > gg.r * gg.r) continue;
            if (d2 >= (gg.r - 1) * (gg.r - 1)) return material_at(E, gg.of, f, fu, fv, false);  // its rim
            // its face, white; its needle, dark, from the middle toward the turn it reads
            double sn = 0, cs = 1;
            detmath::sincos_sym(gg.needle, sn, cs);
            const double along = du * sn + dv * cs, off = std::fabs(du * cs - dv * sn);
            if (along >= -0.5 && along <= gg.r - 1.2 && off <= 0.6) return Paint{kSoot, 2};
            return Paint{kWhite, 7};
        }
        for (const DressSet::Mark& m : D->marks) {
            if (m.faces == 1) continue;
            const int u = cell(fu), v = cell(P.h - 1 - fv), W = cell(P.w), H = cell(P.h);  // (v down from its top)
            bool on = false;
            if (m.kind == 0) {
                // an arrow: a shaft and a head, pointing east or west
                const int shaft = std::max(1, H / 6), mid = H / 2, x0 = std::max(1, W / 6), x1 = W - 1 - x0, head = std::max(2, std::min((H - 2) / 2, W / 3));
                const int along = m.way > 0 ? u : W - 1 - u, off = std::abs(2 * v + 1 - H) / 2;
                if (along >= x0 && along <= x1 - 1 && v >= mid - (shaft + 1) / 2 && v < mid - (shaft + 1) / 2 + shaft) on = true;
                if (along <= x1 && along > x1 - head && off <= x1 - along) on = true;
            } else if (m.kind == 1) {
                // bars across it, the even ones shorter
                const int room = H - 2, bt = std::max(1, room / (2 * m.count - 1)), used = bt * (2 * m.count - 1), first = 1 + std::max(0, room - used) / 2;
                const int k = v >= first ? (v - first) / bt : -1, inset = std::max(1, W / 6);
                if (k >= 0 && k < 2 * m.count - 1 && k % 2 == 0 && u >= inset && u < W - inset - ((k / 2) % 2 == 1 ? std::max(1, W / 4) : 0)) on = true;
            } else if (m.live && m.c > 0) {
                const int side = m.c * m.n, gx = (W - side) / 2, gy = (H - side) / 2;
                if (u >= gx && u < gx + side && v >= gy && v < gy + side) on = (*m.live)[static_cast<std::size_t>((v - gy) / m.c * m.n + (u - gx) / m.c)] != 0;
                if (on && m.relief != 0) {
                    const int cu = (u - gx) / m.c, cv = (v - gy) / m.c;
                    const auto live = [&](int a, int b) { return a >= 0 && b >= 0 && a < m.n && b < m.n && (*m.live)[static_cast<std::size_t>(b * m.n + a)] != 0; };
                    const bool up = !live(cu, cv - 1) && (v - gy) % m.c == 0, down = !live(cu, cv + 1) && (v - gy) % m.c == m.c - 1;
                    return relief_at(dress_at(E, m.of, P.of, f, fu, fv, P.round), m.relief, up, down);
                }
            }
            if (on) return m.relief != 0 ? relief_at(dress_at(E, m.of, P.of, f, fu, fv, P.round), m.relief, false, false) : dress_at(E, m.of, P.of, f, fu, fv, P.round);
        }
        for (const DressSet::Studs& s : D->studs) {
            const int u = cell(ru - P.w / 2 + s.pitch * 64 + s.pitch / 2.0), v = cell(fv);
            if (v >= s.v && v < s.v + s.size && floor_mod(u, s.pitch) < s.size) {
                Paint p = material_at(E, s.of, g, ru, fv, P.round);
                p.tone = std::max(p.tone + 2, 6);
                return p;
            }
        }
        for (const DressSet::Band& b : D->bands)
            if (fv >= b.v0 && fv < b.v1) {
                Paint p = dress_at(E, b.of, P.of, g, ru, fv - b.v0, P.round);
                if (b.v1 - b.v0 >= 2 && fv >= b.v1 - 1) p.tone += 1;  // the lit top of a hoop
                return p;
            }
        for (const std::vector<DressSet::Frieze>* list : {&D->friezes, &D->patterns})
            for (const DressSet::Frieze& z : *list) {
                if (fv < z.v0 || fv >= z.v1) continue;
                // (round a round part that turns, its cells go round: they repeat round it)
                const double x = ru - z.x0;
                const bool wraps = P.round && turn != 0;
                if (!wraps && x < 0) continue;
                const int col = wraps ? floor_mod(cell(x / z.c), std::max(1, z.n)) : cell(x / z.c), row = cell((z.v1 - 1e-9 - fv) / z.c);
                if (col < 0 || col >= z.n || row < 0 || row >= z.rows) continue;
                if (!live_at(z, col, row)) {
                    if (z.relief < 0) continue;
                    continue;
                }
                const Paint p = dress_at(E, z.of, P.of, g, ru, fv, P.round);
                if (z.relief == 0) return p;
                const int in = cell((z.v1 - 1e-9 - fv)) - row * z.c;
                return relief_at(p, z.relief, in == 0 && !live_at(z, col, row - 1), in == z.c - 1 && !live_at(z, col, row + 1));
            }
    }
    Paint p = material_at(E, P.of, g, ru, fv, P.round, fold);
    if (E.look.snowy && f.n.z > 0.72) return Paint{kSnow, f.band + 1};
    if (D)
        for (const DressSet::Panel& q : D->panels) {
            const double cw = P.w / q.cols, ch = P.h / q.rows;
            const int col = std::clamp(cell(fu / cw), 0, q.cols - 1), row = std::clamp(cell((P.h - 1e-9 - fv) / ch), 0, q.rows - 1);
            if (q.live && !(*q.live)[static_cast<std::size_t>(row) * static_cast<std::size_t>(q.cols) + static_cast<std::size_t>(col)]) continue;
            const int u0 = cell(col * cw), u1 = cell((col + 1) * cw), v0 = cell(row * ch), v1 = cell((row + 1) * ch);
            const int iu = cell(fu) - u0, iv = cell(P.h - 1e-9 - fv) - v0, nu = u1 - u0, nv = v1 - v0;
            if (nu < 2 || nv < 2) continue;
            const bool edge_lo = iu == 0 || iv == 0, edge_hi = iu == nu - 1 || iv == nv - 1;
            if (q.kind == 0) {
                // a panel: a field set in, its upper and west edges in shade, its lower and east edges lit
                if (std::min(nu, nv) >= 4) p.tone += edge_lo ? -2 : edge_hi ? 1 : -1;
                else if (edge_hi) p.tone -= 2;
            } else if (q.kind == 1) {
                // louvres: slats, each lit above and dark below
                const int pitch = S.pick(2, 2, 3);
                if (edge_hi && iu == nu - 1) p.tone -= 2;
                else p.tone += floor_mod(iv, pitch) == pitch - 1 ? -2 : (pitch > 2 && floor_mod(iv, pitch) == 0 ? 1 : 0);
            } else if (q.kind == 2) {
                // a hatch: its gap round it, a handle on its east side
                if (edge_lo || edge_hi) p.tone -= 2;
                else if (nu >= 5 && iu == nu - 3 && iv == nv / 2) p = Paint{kBrass, 7};
            } else if (q.kind == 4) {
                // battens: a frame of boards round each cell, lit, and a brace across it (not at 16, where it is a smear)
                const int bw = S.pick(1, 1, 2);
                if (iu < bw || iu >= nu - bw || iv < bw || iv >= nv - bw) p.tone += 1;
                else if (!S.small() && std::abs(iu * nv / std::max(1, nu) - iv) < 1) p.tone += 1;
            } else if (q.kind == 5) {
                // straps of iron across it, riveted
                const int sw = S.pick(1, 1, 2);
                if (iu < sw || iu >= nu - sw) {
                    Paint m = metal_at(Metal::iron, g, E.id, E.look, (!S.small() && floor_mod(iv, 3) == 1) ? 2 : 0);
                    return m;
                }
            } else if (edge_hi) {
                p.tone -= 2;  // a seam between two plates
            }
            break;
        }
    return p;
}

Skin skin_of(const PartSkin& P) {
    return [P](const Surf& f) { return part_paint(P, f); };
}

// ------------------------------------------------------------- the plan --

Plan plan_of(const ObjectRecord& r) {
    Plan plan;
    plan.nodes.push_back(Node{});
    plan.stacks.push_back(StackPlan{-1, 0});
    int cur = 0;
    bool any_part = false;  // the stack at hand has a part
    // what the next dress line dresses: 1 the last part of the node, 2 the last part that hangs, 3 the last that is held
    int where = 0;
    // what the next `hangs` hangs from: 1 an arm (`hook_arm`), 2 a join (`hook_join`)
    int hook = 0, hook_arm = -1, hook_join = -1, last_arm = -1;
    HangStack* hanging = nullptr;  // (refreshed after every push into the vectors that hold it)
    const auto stacks_of = [&]() -> std::vector<HangStack>* {
        if (hook == 1 && hook_arm >= 0) return &plan.arms[static_cast<std::size_t>(hook_arm)].hung;
        if (hook == 2 && hook_join >= 0) return &plan.joins[static_cast<std::size_t>(hook_join)].hung;
        return nullptr;
    };
    for (int i = 0; i < static_cast<int>(r.lines.size()); ++i) {
        const ThingLine& l = r.lines[static_cast<std::size_t>(i)];
        Node& node = plan.nodes[static_cast<std::size_t>(cur)];
        if (l.word == "group") {
            plan.group = i;
        } else if (l.word == "made") {
            plan.made = i;
        } else if (l.word == "machine") {
            // (the grammar of a made machine: see machine_style)
        } else if (l.word == "stack") {
            if (!any_part && plan.stacks.size() == 1 && plan.stacks[0].line < 0) {
                plan.stacks[0].line = i;
            } else {
                plan.nodes.push_back(Node{});
                cur = static_cast<int>(plan.nodes.size()) - 1;
                plan.stacks.push_back(StackPlan{i, cur});
            }
            any_part = false, where = 0, hook = 0, last_arm = -1;
        } else if (l.word == "part") {
            node.parts.push_back(Piece{i, {}, {}, {}});
            any_part = true, where = 1, hook = 0, last_arm = -1;
            if (l.kind == "frame") {
                // what hangs next hangs from its beam: an arm of no line
                ArmPlan beam;
                beam.node = cur, beam.on = static_cast<int>(node.parts.size()) - 1;
                plan.arms.push_back(beam);
                plan.nodes[static_cast<std::size_t>(cur)].arms.push_back(static_cast<int>(plan.arms.size()) - 1);
                hook = 1, hook_arm = static_cast<int>(plan.arms.size()) - 1;
            }
        } else if (l.word == "holds") {
            if (node.parts.empty()) continue;
            node.parts.back().holds.push_back(i);
            node.parts.back().held_dress.push_back({});
            where = 3;
        } else if (l.word == "fork") {
            if (node.parts.empty()) continue;
            plan.nodes.push_back(Node{});
            const int child = static_cast<int>(plan.nodes.size()) - 1;
            plan.nodes[static_cast<std::size_t>(cur)].fork = i;
            plan.nodes[static_cast<std::size_t>(cur)].child = child;
            plan.nodes[static_cast<std::size_t>(child)].parent = cur;
            cur = child;
            where = 0, hook = 0, last_arm = -1;
        } else if (l.word == "join") {
            JoinPlan j;
            j.line = i;
            j.node = plan.nodes[static_cast<std::size_t>(cur)].parent >= 0 ? cur : -1;
            plan.joins.push_back(j);
            hook = 2, hook_join = static_cast<int>(plan.joins.size()) - 1, where = 0, last_arm = -1;
        } else if (l.word == "arm") {
            if (node.parts.empty()) continue;
            ArmPlan a;
            a.line = i, a.node = cur, a.on = static_cast<int>(node.parts.size()) - 1;
            plan.arms.push_back(a);
            last_arm = static_cast<int>(plan.arms.size()) - 1;
            plan.nodes[static_cast<std::size_t>(cur)].arms.push_back(last_arm);
            hook = 1, hook_arm = last_arm, where = 0;
        } else if (l.word == "branch") {
            if (last_arm < 0) continue;
            ArmPlan a;
            a.line = i, a.node = cur, a.on = plan.arms[static_cast<std::size_t>(last_arm)].on, a.parent = last_arm;
            plan.arms.push_back(a);
            const int me = static_cast<int>(plan.arms.size()) - 1;
            plan.arms[static_cast<std::size_t>(last_arm)].branches.push_back(me);
            last_arm = me;
            hook = 1, hook_arm = me, where = 0;
        } else if (l.word == "tip") {
            if (last_arm >= 0) plan.arms[static_cast<std::size_t>(last_arm)].tip = i;
        } else if (l.word == "hangs") {
            std::vector<HangStack>* stacks = stacks_of();
            if (!stacks) continue;
            if (stacks->empty() || l.has("along")) stacks->push_back(HangStack{l.has("along") ? i : -1, {}});
            stacks->back().parts.push_back(Piece{i, {}, {}, {}});
            where = 2;
        } else if (where == 1) {
            if (!node.parts.empty()) node.parts.back().dress.push_back(i);
        } else if (where == 2) {
            std::vector<HangStack>* stacks = stacks_of();
            if (stacks && !stacks->empty() && !stacks->back().parts.empty()) stacks->back().parts.back().dress.push_back(i);
        } else if (where == 3) {
            if (!node.parts.empty() && !node.parts.back().held_dress.empty()) node.parts.back().held_dress.back().push_back(i);
        }
    }
    (void)hanging;
    return plan;
}


// ------------------------------------------------------------ bent tubes --

std::vector<V3> arc_points(V3 c, V3 e1, V3 e2, double R, double a0, double a1, int n) {
    std::vector<V3> out;
    n = std::max(2, n);
    for (int k = 0; k <= n; ++k) {
        double sn = 0, cs = 1;
        detmath::sincos_sym(a0 + (a1 - a0) * k / n, sn, cs);
        out.push_back(V3{c.x + R * (cs * e1.x + sn * e2.x), c.y + R * (cs * e1.y + sn * e2.y), c.z + R * (cs * e1.z + sn * e2.z)});
    }
    return out;
}

int bent(Solids& so, const std::vector<V3>& path, double r, const Skin& skin) {
    return so.tube(path, std::vector<double>(path.size(), std::max(0.55, r)), skin);
}

// ------------------------------------------------------------ the builder --

namespace {

// The distance along a path to each of its points.
std::vector<double> lengths_of(const std::vector<V3>& path) {
    std::vector<double> out = {0};
    for (std::size_t k = 1; k < path.size(); ++k) {
        const double dx = path[k].x - path[k - 1].x, dy = path[k].y - path[k - 1].y, dz = path[k].z - path[k - 1].z;
        out.push_back(out.back() + std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    return out;
}

// The point a part `f` (0 to 1) of the way along a path.
V3 point_along(const std::vector<V3>& path, double f) {
    if (path.empty()) return V3{};
    if (path.size() == 1) return path[0];
    const std::vector<double> len = lengths_of(path);
    const double want = std::clamp(f, 0.0, 1.0) * len.back();
    for (std::size_t k = 1; k < path.size(); ++k)
        if (want <= len[k] || k + 1 == path.size()) {
            const double seg = std::max(1e-9, len[k] - len[k - 1]), t = std::clamp((want - len[k - 1]) / seg, 0.0, 1.0);
            return V3{path[k - 1].x + (path[k].x - path[k - 1].x) * t, path[k - 1].y + (path[k].y - path[k - 1].y) * t, path[k - 1].z + (path[k].z - path[k - 1].z) * t};
        }
    return path.back();
}

// A sine of the loop: frame f of kSmokeFrames, `speed` times round.
double loop_sin(int frame, int speed) {
    double sn = 0, cs = 1;
    detmath::sincos_sym(static_cast<double>(frame * speed) / kSmokeFrames, sn, cs);
    return sn;
}

}  // namespace

Builder::Builder(const Scale& S, Solids& so, const ObjectRecord& r, const Look& look, Built& out)
    : S_(S), so_(so), r_(r), look_(look), out_(out), T_(S.T), W_(static_cast<double>(S.T) * r.w), Y_(static_cast<double>(S.T) * r.h), plan_(plan_of(r)) {
    env_.S = S;
    env_.look = look;
    env_.id = look.seed;
    env_.V = so.view();
    env_.pic = &so.pic();
}

double Builder::even(double metres) const {
    const double v = metres * T_;
    return v < 1.5 ? 1.0 : 2.0 * std::max(1.0, std::round(v / 2));
}

double Builder::whole(double metres) const { return std::max(1.0, std::round(metres * T_)); }

const ThingLine* Builder::motion(const std::vector<int>& dress, const char* how) const {
    for (const int i : dress) {
        const ThingLine& l = line(i);
        if (l.word == "moves" && l.kind == how) return &l;
    }
    return nullptr;
}

double Builder::turned(const std::vector<int>& dress, double) const {
    const ThingLine* m = motion(dress, "turn");
    if (!m) return 0;
    return static_cast<double>(look_.frame) * m->number("speed") * m->number("way") / kSmokeFrames;
}

double Builder::moved(const std::vector<int>& dress, const char* how, double sc) const {
    const ThingLine* m = motion(dress, how);
    if (!m) return 0;
    const double amount = std::max(std::string_view(how) == "bob" ? 1.0 : 1.0, std::round(m->number("amount") * T_ * sc));
    return std::round(amount * loop_sin(look_.frame, static_cast<int>(m->number("speed")))) * m->number("way");
}

PartSkin Builder::skin_base(const Stuff& of, double cx, double cy, double w, double d, double z0, double h, uint64_t id) const {
    PartSkin P;
    P.E = env_;
    P.E.id = id;
    P.of = of;
    P.x0 = cx - w / 2, P.w = w, P.back = cy - d / 2, P.z0 = z0, P.h = h, P.cx = cx, P.cy = cy;
    return P;
}

// how deep a part stands on the ground, in pixels (to place the axis)
double Builder::depth_of(const ThingLine& l) const {
    const std::string& k = l.kind;
    if (k == "frame" || k == "board" || k == "banner" || k == "net" || k == "sail" || k == "plate" || k == "spark" || k == "flame") return 2;
    if (k == "ring") return whole(l.number("deep"));
    if (k == "wheel") return l.number("flat") > 0 ? even(l.number("wide")) : whole(l.number("deep"));
    if (k == "lying" || k == "bone") return even(k == "bone" ? 2 * l.number("wide") : l.number("tall"));
    const double deep = (k == "block" || k == "slab" || k == "taper" || k == "cap" || k == "basin" || k == "awning" || k == "pile" || k == "desk") ? l.number("deep") : 0;
    return even(deep > 0 ? deep : l.number("wide"));
}

double Builder::node_depth(int node) const {
    double deepest = 0;
    for (int n = node; n >= 0; n = plan_.nodes[static_cast<std::size_t>(n)].child)
        for (const Piece& p : plan_.nodes[static_cast<std::size_t>(n)].parts) deepest = std::max(deepest, depth_of(line(p.line)));
    return deepest;
}

void Builder::build() {
    // the members: where each stands, how large, of which stack
    struct Member {
        double dx, dy, scale;
        int stack;
    };
    std::vector<Member> members;
    const int stacks = static_cast<int>(plan_.stacks.size());
    if (plan_.group >= 0) {
        const ThingLine& g = line(plan_.group);
        const int n = static_cast<int>(g.number("count"));
        const double spread = g.number("spread") * T_, fall = g.number("fall"), turn = g.number("turn");
        static const int kStep[13] = {1, 1, 1, 2, 3, 2, 5, 3, 3, 2, 3, 5, 5};
        // where an automaton's cells live: on a field as wide as needed, row by row, the first n live cells
        std::vector<std::pair<int, int>> cells;
        int field_w = 1, field_h = 1;
        if (g.kind == "cells") {
            field_w = std::max(3, static_cast<int>(std::ceil(std::sqrt(2.0 * n))) + 1);
            const Cells live = automaton(field_w, static_cast<int>(g.number("rule")), static_cast<int>(g.number("start")), true, 0, 4 * n + 4);
            for (int row = 0; row < 4 * n + 4 && static_cast<int>(cells.size()) < n; ++row)
                for (int col = 0; col < field_w && static_cast<int>(cells.size()) < n; ++col)
                    if ((*live)[static_cast<std::size_t>(row * field_w + col)]) cells.push_back({col, row}), field_h = row + 1;
        }
        for (int k = 0; k < n; ++k) {
            double dx = 0, dy = 0;
            if (g.kind == "row") {
                dx = (k - (n - 1) / 2.0) * spread;
            } else if (g.kind == "ring") {
                dx = n > 1 ? spread * detmath::cos_turns((k + 0.5) / n + 0.25 + turn / n) : 0;
                dy = n > 1 ? spread * detmath::sin_turns((k + 0.5) / n + 0.25 + turn / n) : 0;
            } else if (g.kind == "grid") {
                const int cols = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(n))))), rows = (n + cols - 1) / cols;
                dx = (k % cols - (cols - 1) / 2.0) * spread;
                dy = (k / cols - (rows - 1) / 2.0) * spread;
            } else if (g.kind == "spiral") {
                // an open spiral from the middle out, 1 to 3 turns round
                const double t = n > 1 ? static_cast<double>(k) / (n - 1) : 0, round = 1 + 2 * turn;
                dx = spread * t * detmath::cos_turns(t * round + 0.25);
                dy = spread * t * detmath::sin_turns(t * round + 0.25);
            } else if (g.kind == "cells") {
                if (k < static_cast<int>(cells.size())) {
                    dx = (cells[static_cast<std::size_t>(k)].first - (field_w - 1) / 2.0) * spread;
                    dy = (cells[static_cast<std::size_t>(k)].second - (field_h - 1) / 2.0) * spread;
                }
            } else {
                // a cluster: a spiral outward from the first, by the golden angle
                const double rad = n > 1 ? spread * std::sqrt(static_cast<double>(k) / (n - 1)) : 0;
                dx = rad * detmath::cos_turns(k * 0.381966 + 0.15 + turn);
                dy = rad * detmath::sin_turns(k * 0.381966 + 0.15 + turn);
            }
            const double t = n > 1 ? static_cast<double>(floor_mod(k * kStep[std::min(n, 12)], n)) / (n - 1) : 0;
            members.push_back({std::round(dx), std::round(dy), 1 - fall * t, k % std::max(1, stacks)});
        }
    } else {
        // each stack once, where its line says (in the middle, if it says nothing)
        for (int s = 0; s < stacks; ++s) {
            const int at = plan_.stacks[static_cast<std::size_t>(s)].line;
            const double dx = at >= 0 ? line(at).number("at") * T_ : 0.0, dy = at >= 0 ? line(at).number("back") * T_ : 0.0;
            members.push_back({std::round(dx), std::round(dy), 1, s});
        }
    }
    // the axis: in the middle across; half way down the front half of the ground, or as far back as the deepest part and
    // the group need to stand on the ground
    double front = 0;
    for (const Member& m : members) front = std::max(front, m.dy + m.scale * node_depth(plan_.stacks[static_cast<std::size_t>(m.stack)].node) / 2);
    const double ax = std::round(W_ / 2), ay = std::round(std::min(T_ * r_.h / 2, Y_ - front));
    // (a stack that says `on 1` stands on the top of the first stack, of its member)
    std::vector<int> base_spot(members.size(), -1);
    std::vector<double> base_top(members.size(), 0.0), base_x(members.size(), 0.0), base_y(members.size(), 0.0);
    for (std::size_t k = 0; k < members.size(); ++k) {
        const Member& m = members[k];
        const int node = plan_.stacks[static_cast<std::size_t>(m.stack)].node;
        const int sl = plan_.stacks[static_cast<std::size_t>(m.stack)].line;
        const bool on_base = m.stack > 0 && sl >= 0 && line(sl).number("on") > 0;
        // (the first stack of the member this one belongs to: in a group, the member that started the turn of stacks)
        const std::size_t owner = k - static_cast<std::size_t>(m.stack);
        double z0 = 0, gx = ax + m.dx, gy = ay + m.dy;
        int carrier = -1;
        if (on_base && owner < members.size() && base_spot[owner] >= 0) {
            z0 = base_top[owner], carrier = base_spot[owner];
            if (plan_.group >= 0) gx = base_x[owner] + (m.dx - members[owner].dx), gy = base_y[owner] + (m.dy - members[owner].dy);
        }
        const std::size_t before = out_.spots.size();
        const double top = node_at(node, gx, gy, z0, m.scale, carrier, "m" + std::to_string(k), 64 * k, 0);
        if (m.stack == 0 && out_.spots.size() > before) {
            // (the top of the first stack: its highest part that stands)
            int best = -1;
            for (std::size_t q = before; q < out_.spots.size(); ++q)
                if (!out_.spots[q].hangs && (best < 0 || out_.spots[q].z1 > out_.spots[static_cast<std::size_t>(best)].z1)) best = static_cast<int>(q);
            base_spot[k] = best;
            if (best >= 0) base_top[k] = out_.spots[static_cast<std::size_t>(best)].z1, base_x[k] = out_.spots[static_cast<std::size_t>(best)].top_x, base_y[k] = out_.spots[static_cast<std::size_t>(best)].cy;
        }
        for (std::size_t j = 0; j < plan_.joins.size(); ++j)
            if (plan_.joins[j].node < 0) {
                Anchor a;
                a.key = "", a.order = static_cast<int>(k), a.x = ax + m.dx, a.y = ay + m.dy, a.z0 = 0, a.z1 = top, a.sc = m.scale;
                anchors_.push_back({static_cast<int>(j), a});
            }
    }
    joins();
}

double Builder::node_at(int ni, double gx, double gy, double z, double sc, int carrier, const std::string& key, uint64_t salt, double) {
    const Node& node = plan_.nodes[static_cast<std::size_t>(ni)];
    std::vector<int> mine;  // the spots of its parts, by piece
    double ax = gx, ay = gy, lift = 0, top = z;
    for (std::size_t i = 0; i < node.parts.size(); ++i) {
        const Piece& piece = node.parts[i];
        const ThingLine& l = line(piece.line);
        ax += std::round(l.number("aside") * T_ * sc);
        ay += std::round(l.number("toward") * T_ * sc);
        // (a gap of two pixels at the least: one closes under the outlines of the two parts)
        const double gap = l.number("floats") > 0 && (i > 0 || carrier >= 0) ? std::max(2.0, whole(l.number("floats") * sc)) : 0;
        z += gap;
        lift += moved(piece.dress, "bob", sc);
        const uint64_t id = hash3(look_.seed, static_cast<int64_t>(salt) + static_cast<int64_t>(i), 0x51);
        const double x = ax + std::round(r_.lean * z), y = ay + std::round(r_.lean_y * z);
        // what it holds stands on its floor, drawn first, so that glass shows it
        for (std::size_t h = 0; h < piece.holds.size(); ++h) {
            const double floor = z + lift + std::max(1.0, whole(0.03 * sc));
            Placed held = emit(line(piece.holds[h]), piece.held_dress[h], x, y, floor, false, sc, hash3(id, static_cast<int64_t>(h), 0x40));
            held.hangs = true;  // (it stands within what holds it: it is not measured as part of the stack)
            out_.spots.push_back(std::move(held));
        }
        Placed sp = emit(l, piece.dress, x, y, z + lift, false, sc, id);
        sp.floats = gap > 0;
        sp.carrier = i > 0 ? mine.back() : carrier;
        z = sp.z1 - lift;
        // (what stands on a horn, a tusk or a crystal that leans stands on its tip)
        if (sp.top_x != sp.cx) ax += std::round(sp.top_x - sp.cx);
        top = std::max(top, sp.z1);
        mine.push_back(static_cast<int>(out_.spots.size()));
        out_.spots.push_back(std::move(sp));
    }
    // the arms its parts hold out
    for (const int a : node.arms) {
        const ArmPlan& arm = plan_.arms[static_cast<std::size_t>(a)];
        if (arm.parent >= 0 || arm.on < 0 || arm.on >= static_cast<int>(mine.size())) continue;
        const Placed on = out_.spots[static_cast<std::size_t>(mine[static_cast<std::size_t>(arm.on)])];
        const uint64_t id = hash3(look_.seed, static_cast<int64_t>(salt) + a, 0xa2);
        if (arm.line < 0) {
            // from the beam of a frame: what hangs, hangs from its middle (or along it), on a link
            const ThingLine& fl = line(on.line);
            const double t = whole(fl.number("thick") * sc), half = on.w / 2;
            hang_stacks(arm.hung, {V3{on.cx - half, on.cy, on.z1 - t}, V3{on.cx + half, on.cy, on.z1 - t}}, S_.pick(1.0, 2.0, 2.0), stuff_of(fl.of, r_), sc, id, false);
            continue;
        }
        const ThingLine& l = line(arm.line);
        static const double kWays[6][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0, 0}, {0, 0}};
        std::vector<std::pair<double, double>> ways;
        if (l.form.empty() || l.form == "east") ways = {{1.0 * mirror_, 0}};
        else if (l.form == "west") ways = {{-1.0 * mirror_, 0}};
        else if (l.form == "both") ways = {{1, 0}, {-1, 0}};
        else if (l.form == "south") ways = {{0, 1}};
        else if (l.form == "north") ways = {{0, -1}};
        else ways = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        (void)kWays;
        const double t = whole(l.number("thick") * sc), h = on.z1 - on.z0;
        const double za = on.z0 + std::round(l.number("at") * std::max(0.0, h - t)) + t / 2;
        for (const auto& [dx, dy] : ways) arm_at(a, on, V3{on.cx, on.cy, za}, dx, dy, sc, hash3(id, static_cast<int64_t>(dx * 3 + dy), 1));
    }
    // its fork: the parts after it stand so many times on its last part
    if (node.child >= 0 && !mine.empty()) {
        const Placed base = out_.spots[static_cast<std::size_t>(mine.back())];
        const ThingLine& f = line(node.fork);
        const int n = static_cast<int>(f.number("count"));
        const double spread = f.number("spread") * T_ * sc, fall = f.number("fall");
        for (int b = 0; b < n; ++b) {
            double dx = 0, dy = 0;
            if (f.kind == "ring") {
                dx = spread * detmath::cos_turns((b + 0.5) / n + 0.25);
                dy = spread * detmath::sin_turns((b + 0.5) / n + 0.25);
            } else {
                dx = (b - (n - 1) / 2.0) * spread;
            }
            // the middle branch, or the first, as large as its stem; the others smaller by up to `fall`
            const double t = n > 1 ? std::fabs(b - (n - 1) / 2.0) / std::max(0.5, (n - 1) / 2.0) : 0;
            const double bsc = sc * (1 - fall * t);
            const std::string bkey = key + "/" + std::to_string(node.child);
            // a branch beyond the top of what carries it stands on a yoke: a bent arm from the middle of that top out
            // and up to its foot, of the stuff of its stem
            double foot_z = base.z1 - lift;
            int carrier = mine.back();
            const double bx = base.top_x + std::round(dx), by = base.cy + std::round(dy);
            bool beyond = true;
            for (const Rect& r0 : base.tops) beyond = beyond && !(bx >= r0.x0 && bx <= r0.x1 && by >= r0.y0 && by <= r0.y1);
            if (beyond && (dx != 0 || dy != 0)) {
                const ThingLine& stem = line(node.parts.back().line);
                const double ty = std::max(1.0, whole(0.04 * sc)), rise = std::max(1.0, std::round(std::sqrt(dx * dx + dy * dy) * 0.45));
                PartSkin Y = skin_base(stuff_of(stem.of, r_), base.top_x, base.cy, 2, 2, base.z1, rise, hash3(salt, b, 0x40c));
                Y.lid = true;
                std::vector<V3> yoke;
                const int m = 8;
                for (int q = 0; q <= m; ++q) {
                    const double a = static_cast<double>(q) / m;
                    yoke.push_back(V3{base.top_x + dx * a, base.cy + dy * a, base.z1 - lift - ty / 2 + rise * detmath::sin_turns(a * 0.25)});
                }
                bent(so_, yoke, std::max(0.6, ty / 2), skin_of(Y));
                Placed y;
                y.line = node.parts.back().line, y.carrier = mine.back(), y.hangs = false;
                y.cx = bx, y.cy = by, y.z0 = base.z1 - lift, y.z1 = base.z1 - lift + rise, y.w = 2, y.top_x = bx;
                y.feet = base.tops;
                y.tops = {Rect{bx - 1.5, bx + 1.5, by - 1.5, by + 1.5}};
                carrier = static_cast<int>(out_.spots.size());
                out_.spots.push_back(y);
                foot_z = y.z1 - ty / 2;
            }
            // (the branches to the west are mirror images of those to the east: a pair of horns curves apart)
            const int was = mirror_;
            if (dx < 0) mirror_ = -mirror_;
            const double btop = node_at(node.child, bx, by, foot_z, bsc, carrier, bkey + "." + std::to_string(b), salt * 31 + 7 + static_cast<uint64_t>(b) * 997, 0);
            mirror_ = was;
            top = std::max(top, btop);
            for (std::size_t j = 0; j < plan_.joins.size(); ++j)
                if (plan_.joins[j].node == node.child) {
                    Anchor a;
                    a.key = bkey, a.order = b, a.x = bx, a.y = by, a.z0 = foot_z, a.z1 = btop, a.sc = bsc;
                    anchors_.push_back({static_cast<int>(j), a});
                }
        }
    }
    return top;
}

std::vector<V3> Builder::arm_at(int ai, const Placed& on, V3 from, double dx, double dy, double sc, uint64_t id) {
    const ArmPlan& arm = plan_.arms[static_cast<std::size_t>(ai)];
    const ThingLine& l = line(arm.line);
    const Stuff of = stuff_of(l.of, r_);
    const double t = whole(l.number("thick") * sc), rr = std::max(0.6, t / 2), len = std::max(2.0, std::round(l.number("long") * T_ * sc));
    const bool branch = arm.parent >= 0;
    // it leaves the part at its side (a branch leaves its arm where it is)
    double rp = 0;
    if (!branch) rp = on.half ? on.half(std::clamp(from.z - on.z0, 0.0, on.z1 - on.z0)) : on.w / 2;
    PartSkin P = skin_base(of, from.x, from.y, 2 * len, 2, from.z - t / 2, t, id);
    P.lid = true;
    const Skin skin = skin_of(P);
    const auto at_out = [&](double out, double up) { return V3{from.x + dx * out, from.y + dy * out, from.z + up}; };
    std::vector<V3> path;
    if (l.kind == "crook") {
        // up from the top of the part and over: half an ellipse, a bent tube
        const double rise = std::max(1.0, std::round(l.number("rise") * T_ * sc)), z = branch ? from.z : on.z1 - 0.5;
        const V3 o = branch ? from : V3{on.cx, on.cy, z};
        const int n = std::max(8, static_cast<int>(len + rise) / 2);
        for (int k = 0; k <= n; ++k) {
            const double turn = 0.5 * k / n;
            const double out = (len / 2) * (1 - detmath::cos_turns(turn)), up = rise * detmath::sin_turns(turn);
            path.push_back(V3{o.x + dx * out, o.y + dy * out, z + up});
        }
    } else if (l.kind == "bend") {
        // out, then up (or down) and out again, and out: it bends twice
        const double up = std::round(l.number("bend") * len);
        path = {at_out(0, 0), at_out(rp + len / 3, 0), at_out(rp + 2 * len / 3, up), at_out(rp + len, up)};
    } else if (l.kind == "curl") {
        // out, then it curls round in the upright plane of its way, `turns` times, tighter as it goes
        const double straight = rp + len * 0.55, R0 = std::max(1.5, len * 0.22), turns = l.number("turns");
        path = {at_out(0, 0), at_out(straight, 0)};
        const int n = std::max(8, static_cast<int>(turns * 16));
        for (int k = 1; k <= n; ++k) {
            const double a = turns * k / n, R = R0 * (1 - 0.6 * a / std::max(0.25, turns));
            // the circle starts below the end of the straight run and turns upward from it
            const double out = straight + R * detmath::sin_turns(a), up = R0 - R * detmath::cos_turns(a);
            path.push_back(at_out(out, up));
        }
    } else {
        path = {at_out(0, 0), at_out(rp + len, 0)};
    }
    // a solid arm: a bent tube along its path (a straight arm of a lying rod, as it always was)
    if (l.kind == "straight" || l.kind == "bracket") {
        if (dy == 0) so_.lying(path.front(), path.back(), rr, skin);
        else so_.rod(path.front(), path.back(), rr, skin);
    } else {
        bent(so_, path, rr, skin);
    }
    if (l.kind == "bracket") {
        // its strut, from the part below the arm out to it
        const double low = std::max(on.z0, from.z - std::round(0.6 * len));
        so_.rod(V3{from.x + dx * rp, from.y + dy * rp, low}, at_out(rp + std::round(0.7 * len), 0), rr, skin);
    }
    // its tip
    if (arm.tip >= 0) {
        const ThingLine& tl = line(arm.tip);
        const Stuff tof = stuff_of(tl.of, r_);
        PartSkin Q = skin_base(tof, path.back().x, path.back().y, 4, 2, path.back().z - 2, 4, hash3(id, 9, 9));
        Q.lid = true;
        const Skin tskin = skin_of(Q);
        const double size = std::max(2.0, std::round(tl.number("size") * T_ * sc)), tr = std::max(0.55, std::min(rr, size / 4));
        const V3 e = path.back();
        const double ex = dx == 0 && dy == 0 ? 1 : dx, ey = dy;
        if (tl.kind == "hook") {
            // down and round, a J
            std::vector<V3> hook = {e, V3{e.x, e.y, e.z - size * 0.5}};
            for (const V3& q : arc_points(V3{e.x + ex * size * 0.3, e.y + ey * size * 0.3, e.z - size * 0.5}, V3{-ex, -ey, 0}, V3{0, 0, -1}, size * 0.3, 0.0, 0.5, 8)) hook.push_back(q);
            bent(so_, hook, tr, tskin);
        } else if (tl.kind == "ring") {
            const V3 c{e.x, e.y, e.z - size / 2};
            bent(so_, arc_points(c, V3{0, 0, 1}, V3{ex == 0 ? 1 : ex, 0, 0}, size / 2 - tr, 0.0, 1.0, 16), tr, tskin);
        } else if (tl.kind == "knob") {
            so_.tube({e}, {std::max(1.0, size / 2)}, tskin);
        } else if (tl.kind == "fork") {
            // two tines, up and out
            for (const double side : {-1.0, 1.0})
                bent(so_, {e, V3{e.x + ex * size * 0.4 - ey * side * size * 0.3 + (ey == 0 ? 0 : 0), e.y + ey * size * 0.4 + (ey == 0 ? side * 0.01 : 0), e.z + side * size * 0.35},
                             V3{e.x + ex * size * 0.8, e.y + ey * size * 0.8, e.z + side * size * 0.45}},
                     tr, tskin);
        } else {
            // a claw: three curved tines down
            for (int k = -1; k <= 1; ++k) {
                std::vector<V3> tine;
                for (int j = 0; j <= 6; ++j) {
                    const double a = j / 6.0;
                    tine.push_back(V3{e.x + ex * (size * 0.3 * a + k * size * 0.25 * a), e.y + ey * size * 0.3 * a, e.z - size * 0.9 * detmath::sin_turns(a * 0.25)});
                }
                bent(so_, tine, tr, tskin);
            }
        }
    }
    // what hangs from it: from its end, `drop` below, or a part `along` it (a straight arm and a bracket); more stacks at their own `along`
    const double drop = std::round(l.number("drop") * T_ * sc);
    const bool from_end = !(l.kind == "straight" || l.kind == "bracket");
    std::vector<V3> hang_path = path;
    if (!from_end) {
        // (along a straight arm from the side of the part: as it always was)
        const V3 root = at_out(rp, 0);
        hang_path = {root, path.back()};
    }
    {
        std::vector<HangStack> first, more;
        for (const HangStack& h : arm.hung) (h.along_line < 0 ? first : more).push_back(h);
        if (!first.empty()) {
            const double along = from_end ? 1.0 : l.number("along");
            const V3 p = point_along(hang_path, along);
            const double hx = dx > 0 ? std::floor(p.x) : dx < 0 ? std::ceil(p.x) : p.x;
            for (const HangStack& h : first) hang_stack(h, V3{hx, p.y, p.z - rr}, drop, of, sc, hash3(id, 3, static_cast<int64_t>(dx * 5 + dy)));
        }
        if (!more.empty()) hang_stacks(more, hang_path, std::max(1.0, drop), of, sc, hash3(id, 5, 5), false);
    }
    // its branches, from points along it
    for (const int b : arm.branches) {
        const ThingLine& bl = line(plan_.arms[static_cast<std::size_t>(b)].line);
        const V3 p = point_along(path, bl.number("at"));
        std::vector<std::pair<double, double>> ways;
        if (bl.form.empty() || bl.form == "east") ways = {{1, 0}};
        else if (bl.form == "west") ways = {{-1, 0}};
        else if (bl.form == "both") ways = {{1, 0}, {-1, 0}};
        else if (bl.form == "south") ways = {{0, 1}};
        else if (bl.form == "north") ways = {{0, -1}};
        else ways = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& [bx, by] : ways) arm_at(b, on, p, bx, by, sc, hash3(id, b, static_cast<int64_t>(bx * 3 + by)));
    }
    return path;
}

void Builder::hang_stacks(const std::vector<HangStack>& stacks, const std::vector<V3>& path, double drop, const Stuff& of, double sc, uint64_t id, bool) {
    for (std::size_t k = 0; k < stacks.size(); ++k) {
        const HangStack& h = stacks[k];
        const double along = h.along_line >= 0 ? line(h.along_line).number("along") : 0.5;
        const V3 p = point_along(path, along);
        hang_stack(h, V3{std::round(p.x), p.y, p.z}, drop, of, sc, hash3(id, static_cast<int64_t>(k), 0x99));
    }
}

void Builder::hang_stack(const HangStack& h, V3 at, double drop, const Stuff& of, double sc, uint64_t id) {
    if (h.parts.empty()) return;
    // what swings swings as one, on its link, from its pivot
    double swing = 0;
    for (const Piece& p : h.parts) swing = swing != 0 ? swing : moved(p.dress, "swing", sc);
    const double x = at.x, y = at.y, z = at.z;
    if (drop > 0) {
        PartSkin P = skin_base(of, x, y, 1, 1, z - drop, drop, id);
        P.lid = true;
        if (swing == 0) {
            const double x0 = std::floor(x - 0.5);
            so_.box(V3{x0, y - 0.5, z - drop}, V3{x0 + 1, y + 0.5, z + 0.5}, skin_of(P));
        } else {
            so_.rod(V3{x, y, z + 0.5}, V3{x + swing, y, z - drop}, 0.6, skin_of(P));
        }
    }
    double top = z - drop;
    for (std::size_t i = 0; i < h.parts.size(); ++i) {
        const Piece& piece = h.parts[i];
        Placed sp = emit(line(piece.line), piece.dress, x + swing, y, top, true, sc, hash3(id, static_cast<int64_t>(i), 0x77));
        sp.hangs = true;
        top = sp.z0;
        out_.spots.push_back(std::move(sp));
    }
}

std::shared_ptr<const DressSet> Builder::dress_of(const std::vector<int>& lines, double w, double h, double sc, double turn_arc) {
    auto D = std::make_shared<DressSet>();
    const int W = cell(w), H = cell(h);
    D->turn = turn_arc;
    int glow_moves = 0, glow_speed = 1;
    if (const ThingLine* m = motion(lines, "flicker")) glow_moves = 1, glow_speed = static_cast<int>(m->number("speed"));
    if (const ThingLine* m = motion(lines, "pulse")) glow_moves = 2, glow_speed = static_cast<int>(m->number("speed"));
    if (const ThingLine* m = motion(lines, "wave")) D->fold = static_cast<double>(look_.frame * static_cast<int>(m->number("speed"))) / kSmokeFrames * S_.pick(4.0, 5.0, 7.0) * m->number("way");
    for (const int i : lines) {
        const ThingLine& l = line(i);
        const Stuff of = stuff_of(l.of, r_);
        const double at = l.number("at");
        const int rule = static_cast<int>(l.number("rule")), start = static_cast<int>(l.number("start"));
        if (l.word == "band") {
            const double bh = std::min(h, whole(l.number("tall") * sc)), v0 = std::round(at * (h - bh));
            D->bands.push_back({v0, v0 + bh, of});
        } else if (l.word == "studs") {
            const int size = S_.pick(1, 1, 2);
            D->studs.push_back({static_cast<int>(std::round(at * (h - size))), std::max(size + 1, static_cast<int>(std::round(l.number("every") * T_ * sc))), size, of});
        } else if (l.word == "frieze" || l.word == "pattern") {
            const bool all = l.word == "pattern";
            const int c = std::max(1, static_cast<int>(std::round(l.number("cell") * T_ * sc))), n = std::max(1, W / c);
            const int rows = all ? std::max(1, (H + c - 1) / c) : std::max(1, static_cast<int>(std::min(h, whole(l.number("tall") * sc))) / c);
            const double fh = all ? h : rows * c, v0 = all ? 0 : std::round(at * (h - fh));
            const int born = static_cast<int>(l.number("born")), survive = static_cast<int>(l.number("survive")), states = static_cast<int>(l.number("states"));
            Cells live;
            if (all && (born > 0 || states >= 3)) {
                // (a field deep enough for the top too)
                const int deep = std::max(rows, rows + 4);
                live = field(n, deep, born, survive, states, static_cast<int>(l.number("steps")), start, l.free);
            } else {
                live = automaton(n, rule, start, l.free, all ? 0 : n / 2, all ? rows + 4 : rows);
            }
            DressSet::Frieze z{v0, v0 + fh, std::floor((w - n * c) / 2), c, n, all ? rows + 4 : rows, live, of};
            z.relief = static_cast<int>(l.number("relief"));
            z.top = all && l.number("faces") > 0;
            if (all) z.rows = rows + 4;
            (all ? D->patterns : D->friezes).push_back(z);
        } else if (l.word == "panel") {
            const int c = std::max(2, static_cast<int>(std::round(l.number("cell") * T_ * sc))), cols = std::max(1, static_cast<int>(std::lround(w / c))), rows = std::max(1, static_cast<int>(std::lround(h / c)));
            static const char* const kPanels[6] = {"panel", "louvres", "hatch", "seam", "battens", "straps"};
            int kind = 0;
            for (int k = 0; k < 6; ++k)
                if (l.kind == kPanels[k]) kind = k;
            D->panels.push_back({kind, cols, rows, rule >= 0 ? automaton(cols, rule, start, l.free, 0, rows) : nullptr});
        } else if (l.word == "glow") {
            const uint8_t ink = light_ink(l.of);
            const double tall = l.number("tall"), wide = l.number("wide"), m = S_.pick(1, 1, 2);
            DressSet::Glow g{0, 0, w, 0, h, ink, glow_moves, glow_speed};
            if (l.kind == "slot") {
                double sw = wide > 0 ? whole(wide * sc) : S_.pick(1.0, 2.0, 2.0);
                if (W % 2 == 0 && static_cast<int>(sw) % 2 == 1) sw += 1;  // (in the middle of a part of an even width)
                if (sw > w - 2) sw = w >= 4 ? w - 2 : w;
                const double sh = std::min(h, tall > 0 ? whole(tall * sc) : std::max(1.0, std::round(0.6 * h)));
                g.u0 = std::floor((w - sw) / 2), g.u1 = g.u0 + sw, g.v0 = std::round(at * (h - sh)), g.v1 = g.v0 + sh;
            } else if (l.kind == "band") {
                const double bh = std::min(h, tall > 0 ? whole(tall * sc) : S_.pick(1.0, 2.0, 2.0));
                g.kind = 1, g.v0 = std::round(at * (h - bh)), g.v1 = g.v0 + bh;
            } else if (l.kind == "pane") {
                const double pw = std::clamp(wide > 0 ? even(wide * sc) : w - 2 * m, 1.0, w), ph = std::clamp(tall > 0 ? whole(tall * sc) : h - 2 * m, 1.0, h);
                g.kind = 2, g.u0 = std::floor((w - pw) / 2), g.u1 = g.u0 + pw, g.v0 = std::round(at * (h - ph)), g.v1 = g.v0 + ph;
            } else {
                g.kind = l.kind == "whole" ? 3 : 4;
            }
            D->glows.push_back(g);
        } else if (l.word == "mark") {
            DressSet::Mark k{l.kind == "arrow" ? 0 : l.kind == "bars" ? 1 : 2, l.form == "west" ? -1 : 1, static_cast<int>(l.number("count")), 0, 0, nullptr, of};
            if (k.kind == 2) {
                k.n = static_cast<int>(l.number("cells"));
                k.c = std::max(1, (std::min(W, H) - 2) / k.n);
                if (k.c * k.n > std::min(W, H)) k.n = std::max(1, std::min(W, H) / k.c);
                k.live = automaton(k.n, rule, start, l.free, 0, k.n);
            }
            k.faces = static_cast<int>(l.number("faces"));
            k.relief = static_cast<int>(l.number("relief"));
            D->marks.push_back(k);
        } else if (l.word == "gauge") {
            const double r = std::max(S_.pick(2.0, 2.5, 3.0), std::round(l.number("size") * T_ * sc / 2));
            const double needle = 0.12 + 0.6 * static_cast<double>(hash3(look_.seed, i, 0x9a) % 100) / 100.0;
            D->gauges.push_back({std::round(w / 2) + 0.5 * 0, std::round(at * std::max(0.0, h - 2 * r)) + r, std::min(r, std::min(w, h) / 2), of, needle});
        } else if (l.word == "screen") {
            const double sw = std::clamp(even(l.number("wide") * w / T_), 4.0, w), sh = std::clamp(std::round(l.number("tall") * h), 4.0, h);
            DressSet::Screen s{l.kind == "text" ? 0 : l.kind == "trace" ? 1 : 2, std::floor((w - sw) / 2), 0, 0, 0, light_ink(l.of), nullptr, 8, 8};
            s.u1 = s.u0 + sw, s.v0 = std::round(at * (h - sh)), s.v1 = s.v0 + sh;
            s.live = automaton(s.cols, 30, static_cast<int>(hash3(look_.seed, i, 0x5c) & 0xffff) | 1, true, 4, s.rows);
            D->screens.push_back(s);
        } else if (l.word == "keys") {
            const double kh = std::min(h, 2.0 * l.number("rows")), v0 = std::round(at * (h - kh));
            D->keys.push_back({v0, v0 + kh, static_cast<int>(l.number("rows")), light_ink(l.of)});
        } else if (l.word == "bank") {
            const int rows = static_cast<int>(l.number("rows"));
            const double bw = std::clamp(std::round(l.number("wide") * w), 3.0, w), bh = std::min(h, static_cast<double>(rows * S_.pick(2, 2, 3)));
            const int cols = std::max(1, static_cast<int>(bw) / S_.pick(2, 2, 3));
            DressSet::Bank b{std::floor((w - bw) / 2), std::floor((w - bw) / 2) + bw, std::round(at * (h - bh)), std::round(at * (h - bh)) + bh, rows, cols, rule, light_ink(l.of), hash3(look_.seed, i, 0xba)};
            D->banks.push_back(b);
        }
    }
    return D;
}

// A part with its axis at (cx, cy): standing on z, or (hang) hanging from z.
Placed Builder::emit(const ThingLine& l, const std::vector<int>& dress, double cx, double cy, double z, bool hangs, double sc, uint64_t id) {
    const std::string& k = l.kind;
    const Stuff of = stuff_of(l.of, r_);
    Placed sp;
    sp.line = static_cast<int>(&l - r_.lines.data());
    // the parts of objects_things_parts.cpp
    {
        const double h = std::max(1.0, whole(part_height(l) * sc));
        const double z0 = hangs ? z - h : z;
        PartSkin P = skin_base(of, cx, cy, 2, 2, z0, h, id);
        if (emit_new(l, dress, cx, cy, z0, sc, id, P, sp)) {
            sp.top_x = sp.top_x != 0 ? sp.top_x : sp.cx;
            // a fire on its top: flames that rise from it (from the mouth of a basin, the top of anything else)
            for (const int i : dress) {
                const ThingLine& g = line(i);
                if (g.word != "glow" || g.kind != "fire") continue;
                out_.flickers = true, out_.moves = true;
                const double mouth = std::max(1.0, std::round(sp.w * (k == "basin" ? 0.4 : 0.3)));
                out_.flames.push_back(Flame{V3{sp.top_x, cy, sp.z1}, mouth, light_ink(g.of), id, 0});
                break;
            }
            extras(dress, sp, sc, id, P);
            lugs(dress, sp, sc, id);
            return sp;
        }
    }
    const bool ring = k == "ring";
    double w = even(l.number("wide") * sc);
    double h = ring ? std::max(2.0, w) : whole(l.number("tall") * sc);
    if (ring) w = h;
    const double deep = (k == "block" || k == "slab" || k == "taper" || k == "cap") ? l.number("deep") : 0;
    double d = deep > 0 ? even(deep * sc) : w;
    const double z0 = hangs ? z - h : z, z1 = z0 + h;
    cx = centre(cx, w);
    sp.cx = cx, sp.cy = cy, sp.z0 = z0, sp.z1 = z1, sp.w = w, sp.top_x = cx;
    const auto rect = [&](double hw, double hd) { return Rect{cx - hw, cx + hw, cy - hd, cy + hd}; };
    PartSkin P = skin_base(of, cx, cy, w, d, z0, h, id);
    const bool round_kind = k == "drum" || k == "turned" || (k == "taper" && l.form.empty()) || (k == "slab" && l.form == "round") || (k == "post" && l.form.empty()) || k == "cap";
    P.dress = dress_of(dress, w, h, sc, round_kind ? turned(dress, sc) * detmath::kTau * w / 2 : 0.0);
    P.see_through = of.material == glass;
    const DressSet& D = *P.dress;
    const DressSet::Glow* fire = nullptr;
    const DressSet::Glow* core = nullptr;
    for (const DressSet::Glow& g : D.glows) {
        if (g.kind == 4) fire = &g;
        if (g.kind == 2 || g.kind == 3) core = &g;
        if (g.kind == 3) P.see_through = false;
        ++out_.lights;
        if (g.ink == kLamp || g.ink == kBulb || g.kind == 4 || g.moves > 0) out_.flickers = true;
        if (g.kind == 4 || g.moves == 2) out_.moves = true;
    }
    for (const int i : dress) {
        const ThingLine& dl = line(i);
        if (dl.word == "liquid") P.liquid = liquid_ink(dl.of, r_), P.ripple = dl.kind == "ripple" ? 1 : 0;
    }
    P.fire = fire != nullptr;
    double mouth = 0;  // the radius of its mouth, for a fire
    const double hollow = l.number("hollow");
    sp.half = [w](double) { return w / 2; };
    sp.feet = sp.tops = {rect(w / 2, d / 2)};
    if (k == "block" || (k == "slab" && l.form.empty()) || k == "board" || k == "banner" || (k == "post" && l.form == "square")) {
        if (k == "board") d = std::max(2.0, whole(l.number("deep") * sc));
        if (k == "banner") d = 1;
        if (k == "post") d = w;
        P.back = cy - d / 2;
        sp.feet = sp.tops = {rect(w / 2, d / 2)};
        if (k == "banner" && !l.form.empty()) {
            // its lower edge cut in points, or in waves
            const bool points = l.form == "points";
            // (at least two pixels deep: at 16 pixels fewer, larger points)
            const double period = points ? std::max(4.0, even(0.14 * sc)) : std::max(4.0, even(0.26 * sc)), amp = points ? period / 2 : std::max(1.5, period / 4);
            const double x0 = cx - w / 2, phase = D.fold * 0.5;
            const auto cut = [=](double x, double zz) {
                const double u = (x - x0 + phase) / period, fr = u - std::floor(u);
                const double edge = points ? amp * (1 - std::fabs(2 * fr - 1)) : amp * (0.5 + 0.5 * detmath::cos_turns(fr));
                return zz - z0 < std::min(edge, h - 1);
            };
            const int shape = so_.box(V3{cx - w / 2, cy - d / 2, z0}, V3{cx + w / 2, cy + d / 2, z1}, [=](const Surf& f) -> Paint {
                if (cut(f.p.x, f.p.z)) return Paint{kAir, 0};
                return part_paint(P, f);
            });
            so_.open(shape, [=](const V3& q) { return cut(q.x, q.z); });
        } else {
            so_.box(V3{cx - w / 2, cy - d / 2, z0}, V3{cx + w / 2, cy + d / 2, z1}, skin_of(P));
        }
        mouth = w * 0.35;
    } else if (k == "drum" || k == "slab" || k == "post") {
        const double r = w / 2, hole = hollow > 0 ? std::clamp(std::round(hollow * r), 1.0, std::max(1.0, r - 1)) : 0;
        P.round = true, P.rim = hole > 0 ? 0 : r, P.mouth = 0;
        if (k == "post" && (r_.lean != 0 || r_.lean_y != 0) && !hangs) {
            // a post of a stack that leans, leans
            const double dx = std::round(r_.lean * z1) - std::round(r_.lean * z0), dy = std::round(r_.lean_y * z1) - std::round(r_.lean_y * z0);
            so_.rod(V3{cx, cy, z0}, V3{cx + dx, cy + dy, z1}, std::max(0.6, r), skin_of(P));
            sp.tops = {Rect{cx + dx - r, cx + dx + r, cy + dy - r, cy + dy + r}};
        } else if (P.liquid && hole > 0) {
            // a vessel with a liquid in it: the liquid fills its mouth
            P.mouth = hole;
            so_.cylinder(V3{cx, cy, z0}, r, h, skin_of(P));
        } else {
            so_.cylinder(V3{cx, cy, z0}, r, h, skin_of(P), r >= 2 ? hole : 0);
        }
        if (fire && hole > 0 && r >= 2) {
            PartSkin E = P;
            E.mouth = 0;
            so_.disc(V3{cx, cy, z1 - 1}, hole, skin_of(E));
        }
        mouth = hole > 0 ? hole : r * 0.7;
    } else if (k == "turned") {
        const double R = w / 2, foot = l.number("foot") * R, neck = l.number("neck") * R, lip = neck + l.number("lip") * (R - neck);
        const double belly = l.number("belly"), waist = l.number("waist"), shoulder = l.number("shoulder"), kn = l.number("lip") > 0 ? 0.88 : 1.0;
        const Profile profile = [=](double s) {
            const double q = std::clamp(s / h, 0.0, 1.0);
            double r = R;
            if (q <= belly && belly > 0) {
                const double t = 1 - q / belly;
                r = foot + (R - foot) * std::sqrt(std::max(0.0, 1 - t * t));
            } else if (q <= kn) {
                const double t = kn > belly ? (q - belly) / (kn - belly) : 1.0;
                r = neck + (R - neck) * detmath::pow(std::max(0.0, 1 - t * t), 0.5 + shoulder);
            } else {
                r = neck + (lip - neck) * (q - kn) / (1 - kn);
            }
            if (waist > 0) {
                const double b = (q - 0.5) / 0.28;
                r *= 1 - waist * std::max(0.0, 1 - b * b);
            }
            return std::max(0.6, r);
        };
        const double rt = profile(h), rf = profile(0);
        P.round = true, P.rim = hollow > 0 ? 0 : rt;
        P.mouth = hollow > 0 && rt >= 2 ? std::clamp(std::round(hollow * rt), 1.0, std::max(1.0, rt - 1)) : 0;
        if (P.liquid && P.mouth <= 0 && P.see_through) {
            // a liquid in glass: a body of it inside, to its level, that the glass shows
            double level = 0.8;
            for (const int i : dress)
                if (line(i).word == "liquid") level = line(i).number("level");
            const double lh = std::max(1.0, std::round(level * h));
            PartSkin Q = skin_base(Stuff{coat, P.liquid, 0}, cx, cy, w, w, z0, lh, hash3(id, 7, 7));
            Q.mouth = 1e9, Q.liquid = P.liquid, Q.ripple = P.ripple;
            so_.revolve(V3{cx, cy, z0 + 1}, std::max(1.0, lh - 1), [=](double s) { return std::max(0.5, profile(s + 1) - 1.0); }, [=](const Surf& f) -> Paint {
                if (f.face == Face::top) return liquid_at(Q, f, f.p.x - cx, f.p.y - cy);
                const Paint p = glows(Q.liquid) ? Paint{Q.liquid, Q.E.look.dusk ? 7 : 5} : Paint{Q.liquid, f.band};
                return p;
            });
        }
        so_.revolve(V3{cx, cy, z0}, h, profile, skin_of(P));
        sp.half = profile;
        sp.feet = {rect(std::max(1.0, rf), std::max(1.0, rf))};
        sp.tops = {rect(std::max(1.0, rt), std::max(1.0, rt))};
        mouth = P.mouth > 0 ? P.mouth : rt * 0.7;
    } else if (k == "taper") {
        const double tv = l.number("top") * T_ * sc, wt = tv < 0.75 ? 0 : even(l.number("top") * sc);
        const double r0 = w / 2, r1 = wt / 2;
        sp.half = [=](double s) { return r0 + (r1 - r0) * std::clamp(s / h, 0.0, 1.0); };
        sp.w = std::max(w, wt);
        P.x0 = cx - sp.w / 2, P.w = sp.w;
        if (l.form == "pyramid") {
            const double d0 = d / 2, d1 = w > 0 ? d0 * r1 / r0 : 0;
            P.back = cy - std::max(d0, d1);
            // its four slopes, its top and its foot
            std::vector<HalfSpace> planes;
            const auto side = [&](V3 n, V3 at, int slope) {
                HalfSpace hs;
                hs.n = n, hs.at = at, hs.face = Face::side, hs.slope = slope;
                planes.push_back(hs);
            };
            side(V3{0, h, d0 - d1}, V3{cx, cy + d0, z0}, 0);
            side(V3{h, 0, r0 - r1}, V3{cx + r0, cy, z0}, 1);
            side(V3{-h, 0, r0 - r1}, V3{cx - r0, cy, z0}, 2);
            side(V3{0, -h, d0 - d1}, V3{cx, cy - d0, z0}, 3);
            HalfSpace up;
            up.n = V3{0, 0, 1}, up.at = V3{cx, cy, z1}, up.face = Face::top;
            planes.push_back(up);
            HalfSpace down;
            down.n = V3{0, 0, -1}, down.at = V3{cx, cy, z0}, down.face = Face::side, down.slope = 3;
            planes.push_back(down);
            const double mw = std::max(r0, r1), md = std::max(d0, d1);
            so_.convex(planes, V3{cx - mw, cy - md, z0}, V3{cx + mw, cy + md, z1}, skin_of(P));
            sp.feet = {rect(std::max(1.0, r0), std::max(1.0, d0))};
            sp.tops = {rect(std::max(1.0, r1), std::max(1.0, d1))};
            mouth = r1 * 0.6;
        } else {
            P.round = true, P.rim = hollow > 0 ? 0 : r1;
            P.mouth = hollow > 0 && r1 >= 2 ? std::clamp(std::round(hollow * r1), 1.0, std::max(1.0, r1 - 1)) : 0;
            so_.revolve(V3{cx, cy, z0}, h, [=](double s) { return std::max(r1 > 0 ? 0.6 : 0.0, r0 + (r1 - r0) * std::clamp(s / h, 0.0, 1.0)); }, skin_of(P));
            sp.feet = {rect(std::max(1.0, r0), std::max(1.0, r0))};
            sp.tops = {rect(std::max(1.0, r1), std::max(1.0, r1))};
            mouth = P.mouth > 0 ? P.mouth : r1 * 0.7;
        }
    } else if (k == "cap") {
        const double r = w / 2;
        P.round = l.form != "pyramid";
        if (l.form.empty()) {
            so_.dome(V3{cx, cy, z0}, r, std::min(h, r), skin_of(P));
            if (h > r) sp.z1 = z0 + r;  // (a dome is no higher than half a ball)
            sp.half = [=](double s) { return r * std::sqrt(std::max(0.0, 1 - (s / std::max(1.0, std::min(h, r))) * (s / std::max(1.0, std::min(h, r))))); };
        } else if (l.form == "cone") {
            so_.cone(V3{cx, cy, z0}, r, h, skin_of(P));
            sp.half = [=](double s) { return r * (1 - std::clamp(s / h, 0.0, 1.0)); };
        } else if (l.form == "pyramid") {
            so_.pyramid(V3{cx, cy, z0}, r, d / 2, h, skin_of(P));
            sp.half = [=](double s) { return r * (1 - std::clamp(s / h, 0.0, 1.0)); };
        } else if (l.form == "vault") {
            // a vault: the upper part of a cylinder that lies east and west, as the lid of a chest
            const double hd = d / 2, hv = std::min(h, hd), R = (hd * hd + hv * hv) / (2 * hv), zc = z0 + hv - R;
            P.round = false;
            const int shape = so_.lying(V3{cx - r, cy, zc}, V3{cx + r, cy, zc}, R, [=](const Surf& f) -> Paint {
                if (f.p.z < z0) return Paint{kAir, 0};
                return part_paint(P, f);
            });
            so_.open(shape, [=](const V3& q) { return q.z < z0; });
            sp.z1 = z0 + hv;
        } else {
            // a finial: beads turned on a stem, each smaller than the one below, the last drawn to a point
            const int beads = static_cast<int>(l.number("beads"));
            const double stem = std::max(0.6, r * 0.3);
            const Profile profile = [=](double s) {
                const double q = std::clamp(s / h, 0.0, 1.0) * beads, fr = q - std::floor(q), size = 1 - 0.45 * std::floor(q) / beads;
                if (q >= beads - 0.5) return std::max(0.0, r * size * (beads - q) * 1.6);
                return std::max(stem, r * size * std::sqrt(std::max(0.0, 1 - (2 * fr - 1) * (2 * fr - 1))));
            };
            so_.revolve(V3{cx, cy, z0}, h, profile, skin_of(P));
            sp.half = profile;
        }
        sp.tops = {l.form == "vault" ? rect(r, 1) : rect(1, 1)};
        mouth = 1;
    } else if (k == "legs") {
        const int n = static_cast<int>(l.number("count"));
        const double t = whole(l.number("thick") * sc), rr = std::max(0.6, t / 2), R0 = w / 2, R1 = std::min(even(l.number("top") * sc) / 2, l.number("top") * T_ * sc < 0.75 ? 0.0 : 64.0);
        P.lid = false;
        sp.feet.clear();
        if (l.form == "trestle") {
            // two pairs of legs that lean together, and a beam across them
            const double half = std::max(1.0, R1);
            for (const double side : {-1.0, 1.0}) {
                const double x = cx + side * (R0 - rr);
                for (const double fb : {-1.0, 1.0}) {
                    so_.rod(V3{x, cy + fb * half, z0}, V3{x, cy, z1 - t}, rr, skin_of(P));
                    // (a foot is as wide as the touch needs, and no wider than the trestle itself)
                    sp.feet.push_back(Rect{std::max(x - 1, cx - R0), std::min(x + 1, cx + R0), cy + fb * half - 1, cy + fb * half + 1});
                }
            }
            so_.box(V3{cx - R0, cy - std::max(1.0, t / 2), z1 - t}, V3{cx + R0, cy + std::max(1.0, t / 2), z1}, skin_of(P));
            sp.tops = {rect(R0, std::max(1.0, t / 2))};
        } else {
            for (int i = 0; i < n; ++i) {
                // (three: one to the front, two behind; four: at the corners)
                const double turn = (n == 4 ? 0.125 : 0.25) + static_cast<double>(i) / n, c = detmath::cos_turns(turn), s = detmath::sin_turns(turn);
                so_.rod(V3{cx + R0 * c, cy + R0 * s, z0}, V3{cx + R1 * c, cy + R1 * s, z1 - 1}, rr, skin_of(P));
                // (a foot is as wide as the touch needs, and reaches no further out than the legs themselves)
                const double out = std::max(1.0, R0);
                sp.feet.push_back(Rect{std::max(cx + R0 * c - 1, cx - out), std::min(cx + R0 * c + 1, cx + out), std::max(cy + R0 * s - 1, cy - out), std::min(cy + R0 * s + 1, cy + out)});
            }
            // the ring that holds them together above, and carries what stands on them
            const double plate = std::max(1.0, R1 + rr);
            PartSkin Q = P;
            Q.round = true, Q.rim = 0;
            so_.cylinder(V3{cx, cy, z1 - 1}, plate, 1, skin_of(Q));
            sp.tops = {rect(plate, plate)};
        }
        sp.half = [=](double s) { return R0 + (std::max(1.0, R1) - R0) * std::clamp(s / h, 0.0, 1.0); };
        mouth = std::max(1.0, R1);
    } else if (k == "cage") {
        const double r = w / 2, t = whole(l.number("thick") * sc), plate = h >= 3 ? 1 : 0;
        // as many bars as it has, where a pixel of air parts them across its front; fewer, where the tile is too small for
        // that (so that what glows within shows)
        const int n = std::min(static_cast<int>(l.number("bars")), std::max(2, static_cast<int>(std::floor(4 * r / (2 * t + 1)))));
        PartSkin Q = P;
        Q.lid = true;
        const bool square = l.form == "square";
        // its plates below and above, its bars between them, and its middle if it glows
        if (plate > 0) {
            if (square) {
                so_.box(V3{cx - r, cy - r, z0}, V3{cx + r, cy + r, z0 + 1}, skin_of(Q));
                so_.box(V3{cx - r, cy - r, z1 - 1}, V3{cx + r, cy + r, z1}, skin_of(Q));
            } else {
                Q.round = true;
                so_.cylinder(V3{cx, cy, z0}, r, 1, skin_of(Q));
                so_.cylinder(V3{cx, cy, z1 - 1}, r, 1, skin_of(Q));
            }
        }
        const double spin = turned(dress, sc);
        for (int i = 0; i < n; ++i) {
            double bx = 0, by = 0;
            if (square) {
                // round its four sides, from its south-west corner
                const double q = 4.0 * i / n, f = q - std::floor(q);
                const int side = static_cast<int>(q) % 4;
                const double a = (2 * f - 1) * (r - t / 2);
                bx = side == 0 ? a : side == 1 ? r - t / 2 : side == 2 ? -a : -(r - t / 2);
                by = side == 0 ? r - 0.5 : side == 1 ? (r - 0.5) * (1 - 2 * f) : side == 2 ? -(r - 0.5) : (r - 0.5) * (2 * f - 1);
            } else {
                const double turn = (i + 0.5) / n + spin / std::max(1, n);
                bx = (r - t / 2) * detmath::sin_turns(turn), by = (r - 0.5) * detmath::cos_turns(turn);
            }
            const double x0 = std::clamp(std::floor(cx + bx - t / 2 + 0.5), cx - r, cx + r - t);
            so_.box(V3{x0, cy + by - 0.5, z0 + plate}, V3{x0 + t, cy + by + 0.5, z1 - plate}, skin_of(Q));
        }
        if (core && h - 2 * plate >= 1) {
            PartSkin G = P;
            G.dress = std::make_shared<DressSet>();
            const uint8_t ink = core->ink;
            const int moves = core->moves, speed = core->speed;
            const double rc = r >= 3 ? r - 1 : std::max(0.6, r - 0.5), zc = z0 + plate, hc = h - 2 * plate;
            const Env E = env_;
            const Skin glow = [=](const Surf& f) { return glow_at(E, ink, 3, f, f.face == Face::top ? 1.0 : (f.p.z - zc) / std::max(1.0, hc), moves, speed); };
            if (square) so_.box(V3{cx - rc, cy - rc, zc}, V3{cx + rc, cy + rc, zc + hc}, glow);
            else so_.cylinder(V3{cx, cy, zc}, rc, hc, glow);
        }
        sp.feet = sp.tops = {rect(r, r)};
        mouth = r * 0.7;
    } else if (k == "frame") {
        const double t = whole(l.number("thick") * sc), half = w / 2, td = std::max(1.0, t / 2);
        const bool arch = l.form == "arch";
        const double R = arch ? std::min(half, h - 1) : 0, zc = z1 - R;  // an arch: its radius, the height of its middle
        so_.box(V3{cx - half, cy - td, z0}, V3{cx - half + t, cy + td, arch ? zc : z1 - t}, skin_of(P));
        so_.box(V3{cx + half - t, cy - td, z0}, V3{cx + half, cy + td, arch ? zc : z1 - t}, skin_of(P));
        if (arch) {
            const double in = std::max(0.0, R - t);
            const auto gap = [=](double x, double zz) {
                const double u = x - cx, v = zz - zc;
                return v < 0 || u * u + v * v < in * in;
            };
            const int shape = so_.lying(V3{cx, cy - td, zc}, V3{cx, cy + td, zc}, R, [=](const Surf& f) -> Paint {
                if (gap(f.p.x, f.p.z)) return Paint{kAir, 0};
                return part_paint(P, f);
            });
            so_.open(shape, [=](const V3& q) { return gap(q.x, q.z); });
            sp.tops = {rect(std::max(2.0, R / 3), td)};
        } else {
            so_.box(V3{cx - half, cy - td, z1 - t}, V3{cx + half, cy + td, z1}, skin_of(P));
            sp.tops = {rect(half, td)};
        }
        sp.feet = {Rect{cx - half, cx - half + t, cy - td, cy + td}, Rect{cx + half - t, cx + half, cy - td, cy + td}};
        mouth = half * 0.5;
    } else if (ring) {
        const double R = w / 2, t = whole(l.number("thick") * sc), td = std::max(1.0, whole(l.number("deep") * sc) / 2), in = R - t >= 0.75 ? R - t : 0, zc = z0 + R;
        const auto gap = [=](double x, double zz) {
            const double u = x - cx, v = zz - zc;
            return u * u + v * v < in * in;
        };
        const int shape = so_.lying(V3{cx, cy - td, zc}, V3{cx, cy + td, zc}, R, [=](const Surf& f) -> Paint {
            if (gap(f.p.x, f.p.z)) return Paint{kAir, 0};
            return part_paint(P, f);
        });
        so_.open(shape, [=](const V3& q) { return gap(q.x, q.z); });
        const double chord = std::max(1.0, std::sqrt(2 * R));
        sp.feet = sp.tops = {rect(chord, td)};
        sp.half = [=](double s) { return std::sqrt(std::max(0.0, R * R - (s - R) * (s - R))); };
        mouth = 1;
    }
    if (fire) out_.flames.push_back(Flame{V3{cx, cy, sp.z1}, std::max(1.0, mouth), fire->ink, id, 0});
    lugs(dress, sp, sc, id);
    P.mouth = P.mouth > 0 ? P.mouth : mouth;
    extras(dress, sp, sc, id, P);
    return sp;
}

// Lugs, handles and rings on the sides of a part: a handle an ear of bent tube, a ring a loop of it from a lug.
void Builder::lugs(const std::vector<int>& dress, const Placed& sp, double sc, uint64_t id) {
    const double h = sp.z1 - sp.z0;
    for (const int i : dress) {
        const ThingLine& g = line(i);
        if (g.word != "lugs") continue;
        const Stuff gof = stuff_of(g.of, r_);
        const double size = std::max(1.0, std::round(g.number("size") * T_ * sc)), zl = sp.z0 + std::round(g.number("at") * (h - 1));
        const double rp = sp.half ? sp.half(zl - sp.z0) : sp.w / 2;
        for (const int dir : {1, -1}) {
            if ((dir > 0 && g.form == "west") || (dir < 0 && g.form == "east")) continue;
            PartSkin Q = skin_base(gof, sp.cx + dir * rp, sp.cy, size, 1, zl, size, hash3(id, dir, i));
            Q.lid = true;
            if (g.kind == "lug") {
                const double x0 = dir > 0 ? std::floor(sp.cx + rp) - 1 : std::ceil(sp.cx - rp) - size + 1, zb = std::round(zl - size / 2);
                so_.box(V3{x0, sp.cy - std::max(0.5, size / 2), zb}, V3{x0 + size, sp.cy + std::max(0.5, size / 2), zb + size}, skin_of(Q));
                continue;
            }
            // a handle: an ear on its side, half a loop of bent tube; a ring: a whole loop that hangs from a lug
            const double band = S_.pick(0.55, 0.6, 0.8), R = std::max(1.5, size / 2 + 0.5) - band;
            const double ex = sp.cx + dir * (rp - 0.5);
            if (g.kind == "ring") {
                const double x0 = dir > 0 ? std::floor(sp.cx + rp) - 1 : std::ceil(sp.cx - rp) - 1;
                so_.box(V3{x0, sp.cy - 0.5, zl}, V3{x0 + 2, sp.cy + 0.5, zl + 1}, skin_of(Q));
                bent(so_, arc_points(V3{ex + dir * (R + band), sp.cy, zl - R + 0.5}, V3{0, 0, 1}, V3{static_cast<double>(dir), 0, 0}, R, 0.0, 1.0, 16), band, skin_of(Q));
            } else {
                bent(so_, arc_points(V3{ex, sp.cy, zl + 0.5}, V3{0, 0, 1}, V3{static_cast<double>(dir), 0, 0}, R + 0.5, 0.0, 0.5, 12), band, skin_of(Q));
            }
        }
    }
}

// What a part carries besides its dress: a ladder, a rail round its top, a plant in it; and what of it moves as light
// over it (steam, smoke, drips, a stream, arcs).
void Builder::extras(const std::vector<int>& dress, const Placed& sp, double sc, uint64_t id, const PartSkin& P) {
    const double h = sp.z1 - sp.z0;
    for (const int i : dress) {
        const ThingLine& l = line(i);
        const Stuff of = stuff_of(l.of, r_);
        PartSkin Q = skin_base(of, sp.cx, sp.cy, std::max(2.0, sp.w), 2, sp.z0, h, hash3(id, i, 0xe7));
        Q.lid = true;
        const double front = sp.feet.empty() ? sp.cy : sp.feet.front().y1;
        if (l.word == "ladder") {
            // two rails up its front, and rungs between them
            const double lw = std::max(3.0, even(l.number("wide") * sc)), x0 = std::round(sp.cx - lw / 2), y = std::max(front, sp.cy) + 0.5, rung = S_.pick(2.0, 3.0, 4.0);
            for (const double x : {x0, x0 + lw - 1}) so_.box(V3{x, y, sp.z0}, V3{x + 1, y + 1, sp.z1 + S_.pick(1.0, 2.0, 2.0)}, skin_of(Q));
            for (double zz = sp.z0 + rung; zz < sp.z1; zz += rung) so_.box(V3{x0 + 1, y, zz}, V3{x0 + lw - 1, y + 1, zz + 1}, skin_of(Q));
        } else if (l.word == "rail") {
            // posts round its top, and a rail on them
            const double rh = std::max(2.0, whole(l.number("tall") * sc)), r = std::max(2.0, sp.w / 2 - 1);
            const int posts = static_cast<int>(l.number("posts"));
            const bool square = !sp.tops.empty() && sp.tops.front().y1 - sp.tops.front().y0 >= sp.w * 0.9 && !P.round;
            for (int k = 0; k < posts; ++k) {
                const double a = (k + 0.5) / posts;
                const double px = std::round(sp.cx + r * detmath::sin_turns(a)), py = sp.cy + r * detmath::cos_turns(a);
                so_.box(V3{px - 0.5, py - 0.5, sp.z1}, V3{px + 0.5, py + 0.5, sp.z1 + rh}, skin_of(Q));
            }
            if (square) {
                const double y0 = sp.tops.front().y0 + 0.5, y1 = sp.tops.front().y1 - 0.5;
                so_.box(V3{sp.cx - r, y1 - 1, sp.z1 + rh - 1}, V3{sp.cx + r, y1, sp.z1 + rh}, skin_of(Q));
                so_.box(V3{sp.cx - r, y0, sp.z1 + rh - 1}, V3{sp.cx + r, y0 + 1, sp.z1 + rh}, skin_of(Q));
            } else {
                level_ring(so_, V3{sp.cx, sp.cy, sp.z1 + rh - 0.5}, r, 1.0, skin_of(Q));
            }
        } else if (l.word == "plant") {
            out_.plants.push_back(PlantSpot{V3{sp.cx, sp.cy, sp.z1}, l.of, 1.0, static_cast<int>(l.number("individual"))});
        } else if (l.word == "moves") {
            Light lt;
            lt.id = hash3(id, i, 0x11);
            lt.speed = static_cast<int>(l.number("speed"));
            if (l.kind == "smoke" || l.kind == "steam") {
                lt.what = l.kind == "smoke" ? Light::smoke : Light::steam;
                lt.at = V3{sp.top_x, sp.cy, sp.z1};
            } else if (l.kind == "drip" || l.kind == "pour") {
                // from its lip on the east (a spout), down to what is below it there: the liquid of a part, or the ground
                lt.what = l.kind == "drip" ? Light::drip : Light::pour;
                const double lip = std::round(sp.cx + std::max(1.0, sp.half ? sp.half(std::max(0.0, h - 1)) : sp.w / 2));
                lt.at = V3{lip + 0.5, sp.cy, sp.z1 - 1};
                double floor = 0;
                for (const Placed& o : out_.spots)
                    if (o.z1 < sp.z0 && o.cx - o.w / 2 <= lip && o.cx + o.w / 2 >= lip + 1) floor = std::max(floor, o.z1);
                lt.to = V3{lip + 0.5, sp.cy, floor};
                lt.r = std::max(2.0, sp.w / 3);
                lt.ink = kThingWater;
                for (const int j : dress)
                    if (line(j).word == "liquid") lt.ink = liquid_ink(line(j).of, r_);
            } else if (l.kind == "arcs") {
                lt.what = Light::arcs;
                lt.at = V3{sp.top_x, sp.cy, sp.z1};
                lt.r = std::max(4.0, sp.w);
                lt.ink = kCyan;
                for (const int j : dress)
                    if (line(j).word == "glow") lt.ink = light_ink(line(j).of);
            } else {
                if (l.kind == "turn" || l.kind == "bob" || l.kind == "swing" || l.kind == "wave" || l.kind == "flicker" || l.kind == "pulse") out_.moves = true;
                continue;
            }
            out_.moves = true;
            out_.lights_over.push_back(lt);
        }
    }
}

void Builder::joins() {
    for (std::size_t j = 0; j < plan_.joins.size(); ++j) {
        const JoinPlan& J = plan_.joins[j];
        const ThingLine& l = line(J.line);
        std::map<std::string, std::vector<Anchor>> by;
        for (const auto& [which, a] : anchors_)
            if (which == static_cast<int>(j)) by[a.key].push_back(a);
        const Stuff of = stuff_of(l.of, r_);
        for (auto& [key, list] : by) {
            std::stable_sort(list.begin(), list.end(), [](const Anchor& a, const Anchor& b) { return a.order < b.order; });
            for (std::size_t k = 0; k + 1 < list.size(); ++k) {
                const Anchor &A = list[k], &B = list[k + 1];
                const double sc = std::min(A.sc, B.sc);
                const double z = std::round(std::min(A.z0 + l.number("at") * (A.z1 - A.z0), B.z0 + l.number("at") * (B.z1 - B.z0)));
                const V3 p1{A.x, A.y, z}, p2{B.x, B.y, z};
                const double span = std::sqrt((p2.x - p1.x) * (p2.x - p1.x) + (p2.y - p1.y) * (p2.y - p1.y));
                const double t = whole(l.number("thick") * sc), rr = std::max(0.6, t / 2), sag = l.number("sag") * span * 0.35;
                const uint64_t id = hash3(look_.seed, static_cast<int64_t>(j) * 64 + static_cast<int64_t>(k), 0x701);
                PartSkin P = skin_base(of, (p1.x + p2.x) / 2, (p1.y + p2.y) / 2, std::max(2.0, std::fabs(p2.x - p1.x)), 2, z - t, t, id);
                // the line it follows: straight, an arch over, or hanging in a curve
                std::vector<V3> path;
                const int n = std::max(4, static_cast<int>(span / 2));
                for (int i = 0; i <= n; ++i) {
                    const double a = static_cast<double>(i) / n;
                    double up = 0;
                    if (l.kind == "arch") up = span / 2 * detmath::sin_turns(a * 0.5);
                    else if (l.kind != "beam" && l.kind != "board") up = -sag * 4 * a * (1 - a);
                    path.push_back(V3{p1.x + (p2.x - p1.x) * a, p1.y + (p2.y - p1.y) * a, z + up});
                }
                const bool along_x = std::fabs(p2.y - p1.y) < 0.5;
                if (l.kind == "beam" || l.kind == "board") {
                    const double bh = l.kind == "board" ? std::max(2.0, whole(l.number("tall") * sc)) : t, bd = l.kind == "board" ? std::max(1.0, rr) : std::max(1.0, rr);
                    P.z0 = z - bh, P.h = bh, P.x0 = std::min(p1.x, p2.x), P.w = std::max(1.0, std::fabs(p2.x - p1.x)), P.back = p1.y - bd;
                    if (along_x) so_.box(V3{std::min(p1.x, p2.x), p1.y - bd, z - bh}, V3{std::max(p1.x, p2.x), p1.y + bd, z}, skin_of(P));
                    else so_.rod(V3{p1.x, p1.y, z - bh / 2}, V3{p2.x, p2.y, z - bh / 2}, std::max(rr, bh / 2), skin_of(P));
                } else if (l.kind == "chain") {
                    // links, each a small loop, one facing the south and the next seen edge on
                    const double link = std::max(2.0, std::round(rr * 3));
                    const std::vector<double> len = lengths_of(path);
                    int count = 0;
                    for (double s = 0; s < len.back(); s += link, ++count) {
                        const V3 a = point_along(path, s / len.back()), b = point_along(path, std::min(1.0, (s + link) / len.back()));
                        if (count % 2 == 0 && link >= 3) {
                            const V3 c{(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
                            const double ux = b.x - a.x, uz = b.z - a.z, ul = std::max(1e-9, std::sqrt(ux * ux + uz * uz));
                            bent(so_, arc_points(c, V3{ux / ul, 0, uz / ul}, V3{-uz / ul, 0, ux / ul}, link / 2, 0.0, 1.0, 10), std::max(0.55, rr * 0.5), skin_of(P));
                        } else {
                            so_.rod(a, b, std::max(0.55, rr * 0.6), skin_of(P));
                        }
                    }
                } else if ((l.kind == "cloth" || l.kind == "net") && along_x) {
                    // a sheet that hangs from the line, its lower edge in the same curve; cloth with folds, a net open between its cords
                    const double sh = std::max(2.0, whole(l.number("tall") * sc)), x0 = std::min(p1.x, p2.x), x1 = std::max(p1.x, p2.x);
                    const bool net = l.kind == "net";
                    const double cellw = std::max(2.0, std::round(S_.pick(3.0, 4.0, 5.0)));
                    const auto below = [=](double x) {
                        const double a = (x - p1.x) / std::max(1e-9, p2.x - p1.x);
                        return z - sag * 4 * a * (1 - a);
                    };
                    PartSkin C = P;
                    C.x0 = x0, C.w = x1 - x0, C.z0 = z - sag - sh, C.h = sh + sag;
                    auto D = std::make_shared<DressSet>();
                    D->fold = static_cast<double>(look_.frame) * 0.0;
                    C.dress = D;
                    const auto out = [=](double x, double zz) {
                        const double top = below(x);
                        if (zz > top || zz < top - sh) return true;
                        if (!net) return false;
                        const int u = floor_mod(cell(x - x0), cell(cellw)), v = floor_mod(cell(top - zz), cell(cellw));
                        return u != 0 && v != 0;
                    };
                    const int shape = so_.box(V3{x0, p1.y - 0.5, z - sag - sh}, V3{x1, p1.y + 0.5, z + 0.5}, [=](const Surf& f) -> Paint {
                        if (out(f.p.x, f.p.z)) return Paint{kAir, 0};
                        return part_paint(C, f);
                    });
                    so_.open(shape, [=](const V3& q) { return out(q.x, q.z); });
                } else {
                    bent(so_, path, l.kind == "arch" ? rr : std::max(0.55, rr * 0.6), skin_of(P));
                }
                // flags along it: small cloths that hang from it, in its two paints by turns
                const int flags = static_cast<int>(l.number("flags"));
                for (int f = 0; f < flags; ++f) {
                    const V3 at = point_along(path, (f + 0.5) / flags);
                    const double fw = std::max(2.0, even(0.12 * sc)), fh = std::max(3.0, whole(0.2 * sc));
                    PartSkin F = skin_base(Stuff{cloth, paint_ink(f % 2 ? r_.trim : r_.paint), 0}, at.x, at.y, fw, 1, at.z - fh, fh, hash3(id, f, 0xf1a9));
                    const double fx0 = at.x - fw / 2, ftop = at.z;
                    const auto cut = [=](double x, double zz) {
                        const double off = std::fabs(x - (fx0 + fw / 2)) / (fw / 2);
                        return zz < ftop - fh * (1 - off);
                    };
                    const int shape = so_.box(V3{fx0, at.y - 0.5, ftop - fh}, V3{fx0 + fw, at.y + 0.5, ftop}, [=](const Surf& s) -> Paint {
                        if (cut(s.p.x, s.p.z)) return Paint{kAir, 0};
                        return part_paint(F, s);
                    });
                    so_.open(shape, [=](const V3& q) { return cut(q.x, q.z); });
                }
                // what hangs from it: from the middle of each span (or along it)
                if (!J.hung.empty()) hang_stacks(J.hung, path, S_.pick(1.0, 1.0, 2.0), of, sc, hash3(id, 3, 3), false);
            }
        }
    }
}

// ------------------------------------------------------------- drawing --

namespace {

// Shade, outline and shadow, as finish() gives them to the hand-made kinds; what glows is lit from within: no shade
// falls on it and no outline darkens it. The inlets of the lines that run on into it cast no shadow of their own.
void finish_thing(Solids& so, int shadow_to) {
    Pic& p = so.pic();
    const Canvas before = p.c;
    so.shade(0, so.count());
    so.outline(0, so.count());
    for (std::size_t i = 0; i < p.c.px.size(); ++i)
        if (glows(before.px[i].ramp)) p.c.px[i] = before.px[i];
    so.shadow(0, shadow_to < 0 ? so.count() : shadow_to, kThingShade, kThingShade2);
}

// The plant of a pot, drawn: its picture, and where its foot stands in the picture of the thing.
struct PlantDrawn {
    Image image;
    int x = 0, y = 0;  // its top left corner, in pixels of the thing's rectangle
};
PlantDrawn plant_drawn(const PlantSpot& spot, const Tint& tint, uint64_t seed, int tile, const Projection& V) {
    PlantDrawn out;
    const PlantRecord* plant = find_plant_record(spot.name);
    if (!plant) return out;
    const PlantPicture pic = draw_plant(*plant, tint, seed, std::clamp(spot.individual, 0, kIndividuals - 1), View::top, tile, kOnBare);
    out.image = pic.image;
    out.x = static_cast<int>(std::floor(spot.mouth.x)) - pic.foot_x;
    out.y = static_cast<int>(std::floor(V.row(spot.mouth))) - pic.foot_y;
    return out;
}

}  // namespace

Built build_thing_in(const Scale& S, Pic& p, const ObjectRecord& r, const Projection& view, const Look& look, const Building* b) {
    Solids so(p, view);
    Built built;
    Builder(S, so, r, look, built).build();
    const int ext = b && !look.inlets.empty() ? inlets(S, so, *b, look) : -1;
    finish_thing(so, ext);
    for (const Flame& f : built.flames) flames(p, so, f, look);
    for (const Light& l : built.lights_over) lights_over(S, p, so, l, look);
    // the plants of its pots, drawn over it once it is rendered
    if (look.overlays && look.tint)
        for (const PlantSpot& spot : built.plants) {
            PlantDrawn d = plant_drawn(spot, *look.tint, look.seed, S.T, view);
            if (d.image.width > 0) look.overlays->push_back(Overlay{std::move(d.image), d.x, d.y});
        }
    return built;
}

namespace {

Built build_thing(const Scale& S, Pic& p, const ObjectRecord& r, const Projection& view, const Look& look) { return build_thing_in(S, p, r, view, look, nullptr); }

// ------------------------------------------------------------ measuring --

struct Measured {
    bool any = false;                           // something that stands is drawn
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;         // the pixels that stand (x1, y1: one beyond), in pixels of the ground's rectangle
    bool shadow = false;
    int sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0;     // its shadow
    bool clipped = false;                       // it is drawn up to the edge of the picture
    Built built;
};

Measured measure(const ObjectRecord& r, int tile, int margin) {
    const Scale S = scale_of(tile);
    const int W = S.T * r.w, H = S.T * r.h;
    Measured m;
    const auto grow = [](bool& any, int& x0, int& y0, int& x1, int& y1, int x, int y) {
        if (!any) x0 = x, y0 = y, x1 = x + 1, y1 = y + 1, any = true;
        x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x + 1), y1 = std::max(y1, y + 1);
    };
    const Projection V = standing_view(static_cast<double>(H));
    // (what moves is measured in every frame of its loop)
    const bool moves = thing_moves(r);
    for (int frame = 0; frame < (moves ? kSmokeFrames : 1); ++frame) {
        Pic p(W, H, margin);
        Look look;
        look.dusk = true;
        look.tile = S.T;
        look.frame = frame;
        Built built = build_thing(S, p, r, V, look);
        for (int y = -margin; y < H + margin; ++y)
            for (int x = -margin; x < W + margin; ++x) {
                const uint8_t ramp = p.get(x, y).ramp;
                if (ramp == kAir) continue;
                if (x == -margin || y == -margin || x == W + margin - 1 || y == H + margin - 1) m.clipped = true;
                if (stands(ramp)) grow(m.any, m.x0, m.y0, m.x1, m.y1, x, y);
                else grow(m.shadow, m.sx0, m.sy0, m.sx1, m.sy1, x, y);
            }
        // (a flame in another frame of the loop may stand higher than in this one)
        for (const Flame& f : built.flames) {
            int n = 1, high = 2;
            flame_size(f, n, high);
            const int fx = static_cast<int>(std::floor(f.mouth.x - n / 2.0 + 0.5)), foot = static_cast<int>(std::floor(V.row(f.mouth))) - 1;
            grow(m.any, m.x0, m.y0, m.x1, m.y1, fx, foot - high + 1);
            grow(m.any, m.x0, m.y0, m.x1, m.y1, fx + n - 1, foot);
        }
        for (const Light& l : built.lights_over) {
            double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            light_box(S, V, l, x0, y0, x1, y1);
            grow(m.any, m.x0, m.y0, m.x1, m.y1, static_cast<int>(std::floor(x0)), static_cast<int>(std::floor(y0)));
            grow(m.any, m.x0, m.y0, m.x1, m.y1, static_cast<int>(std::floor(x1)), static_cast<int>(std::floor(y1)));
        }
        // the plants of its pots, as large as their pictures (in the temperate biome: their size is the same in every one)
        for (const PlantSpot& spot : built.plants) {
            const PlantDrawn d = plant_drawn(spot, Tint{0, 1, 0}, 1, tile, V);
            if (d.image.width <= 0) continue;
            grow(m.any, m.x0, m.y0, m.x1, m.y1, d.x + 1, d.y + 1);
            grow(m.any, m.x0, m.y0, m.x1, m.y1, d.x + d.image.width - 2, d.y + d.image.height - 2);
        }
        if (frame == 0) m.built = std::move(built);
    }
    return m;
}

// How far beyond the rectangle of its ground it is drawn: its solids, and its shadow.
int beyond(const Measured& m, int W, int H, bool shadow) {
    int most = 0;
    if (!shadow && m.any) most = std::max({most, -m.x0, -m.y0, m.x1 - W, m.y1 - H});
    if (shadow && m.shadow) most = std::max({most, -m.sx0, -m.sy0, m.sx1 - W, m.sy1 - H});
    return most;
}

// The widest reach an object may have, on tiles of 32 pixels (that of the tallest hand-made kinds).
constexpr int kWidestReach = 160;

std::string ordinal(int n) { return std::to_string(n) + (n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"); }

// --------------------------------------------------------- the registry --

struct Entry {
    ObjectRecord record;
    std::string name, note;
    ObjectDef def;
    bool fire = false, flickers = false, moves = false;
    const ObjectDef* made = nullptr;  // the hand-made kind it is, opened
    MachineStyle style;               // a made machine: its grammar
};

std::mutex& registry_lock() {
    static std::mutex m;
    return m;
}
std::deque<Entry>& registry() {
    static std::deque<Entry> all;
    return all;
}
std::map<std::string, int>& registry_index() {
    static std::map<std::string, int> all;
    return all;
}

const Entry* entry_of(int number) {
    const std::lock_guard<std::mutex> hold(registry_lock());
    if (number < 0 || number >= static_cast<int>(registry().size())) return nullptr;
    return &registry()[static_cast<std::size_t>(number)];
}

void settle_thing(Building& b, FeatureRng& rng) {
    const Entry* e = entry_of(b.thing);
    if (!e || !e->made) return;
    // the choices its record makes (1 the first of the kind's list); the kind settles the rest by the object's seed, as it
    // settles an object of its own (whatever the thing is called)
    for (const ThingLine& l : e->record.lines)
        if (l.word == "made")
            for (const ObjectDef::Choice& c : e->made->choices) {
                const int v = l.has(c.choice.key) ? static_cast<int>(l.number(c.choice.key)) : 0;
                if (v > 0 && b.*(c.field) < 0) b.*(c.field) = std::min(v, static_cast<int>(c.choice.values.size())) - 1;
            }
    (void)rng;
    FeatureRng own(b.seed, salt(std::string(e->made->info.name) + "_choices"));
    e->made->settle(b, own);
}

void draw_thing_def(const Scale& S, Pic& p, const Building& b, const Look& look) {
    const Entry* e = entry_of(b.thing);
    if (!e) return;
    if (e->made) {
        // a hand-made kind, opened: drawn as it is, in the record's materials, paints and light
        if (std::string_view(e->made->info.name) == "machine") draw_machine_styled(S, p, b, look, e->style);
        else e->made->draw(S, p, b, look);
        recolour_made(p, e->record);
        return;
    }
    build_thing_in(S, p, e->record, object_view(S, b), look, &b);
}

int height_thing(const Scale& S, const Building& b) {
    const Entry* e = entry_of(b.thing);
    if (e && e->made) return std::string_view(e->made->info.name) == "machine" ? machine_height_styled(S, b, e->style) : e->made->height(S, b);
    return e ? static_cast<int>(std::ceil(thing_height(e->record) * S.T)) + S.px(4) : 0;
}

bool moves_thing(const Building& b, const Look& look) {
    const Entry* e = entry_of(b.thing);
    if (e && e->made) return std::string_view(e->made->info.name) == "machine" ? machine_moves_styled(b, e->style) : e->made->moves(b, look);
    return e && (e->fire || e->moves || (look.dusk && e->flickers));
}

std::vector<Round> rounds_thing(const Scale& S, const Building& b, int frame) {
    const Entry* e = entry_of(b.thing);
    if (e && e->made && e->made->rounds && std::string_view(e->made->info.name) != "machine") return e->made->rounds(S, b, frame);
    return {};
}

// The reach of a thing on tiles of 32 pixels: what it needs, in steps of 16 pixels, no less than the least of the
// hand-made kinds and no more than the widest.
int reach_of(const ObjectRecord& r) {
    int reach = 96;
    for (const int tile : {32, 24, 16}) {
        const Scale S = scale_of(tile);
        const Measured m = measure(r, tile, S.px(kWidestReach) + S.T);
        const int need = std::max(beyond(m, S.T * r.w, S.T * r.h, false), beyond(m, S.T * r.w, S.T * r.h, true)) + 1;
        while (reach < kWidestReach && S.px(reach) < need) reach += 16;
    }
    return reach;
}

}  // namespace

const ObjectDef* thing_def(int number) {
    const Entry* e = entry_of(number);
    return e ? &e->def : nullptr;
}

}  // namespace building_detail

using namespace building_detail;

int register_thing(const ObjectRecord& r) {
    const std::string text = write_record(r);
    {
        const std::lock_guard<std::mutex> hold(registry_lock());
        const auto found = registry_index().find(text);
        if (found != registry_index().end()) return found->second;
    }
    Entry e;
    e.record = r;
    e.name = r.name;
    e.note = r.note;
    e.made = made_def(r);
    if (e.made) e.style = machine_style(r);
    for (const ThingLine& l : r.lines) {
        if (l.word == "glow") {
            if (l.kind == "fire") e.fire = true;
            if (l.of.empty() || l.of == "lamp" || l.of == "bulb") e.flickers = true;
        }
        if (l.word == "moves") e.moves = true;
    }
    const int reach = e.made ? e.made->info.reach : reach_of(r);
    const std::lock_guard<std::mutex> hold(registry_lock());
    const auto found = registry_index().find(text);
    if (found != registry_index().end()) return found->second;
    registry().push_back(std::move(e));
    Entry& mine = registry().back();
    if (mine.made) {
        const ObjectKind& k = mine.made->info;
        mine.def = ObjectDef{ObjectKind{mine.name.c_str(), r.w, r.h, k.min_w, k.min_h, k.max_w, k.max_h, reach, mine.note.c_str()}, mine.made->choices, settle_thing, draw_thing_def,
                             height_thing, moves_thing, rounds_thing, mine.made->refuse};
    } else {
        mine.def = ObjectDef{ObjectKind{mine.name.c_str(), r.w, r.h, r.w, r.h, r.w, r.h, reach, mine.note.c_str()}, {}, settle_thing, draw_thing_def, height_thing, moves_thing, nullptr, nullptr};
    }
    const int number = static_cast<int>(registry().size()) - 1;
    registry_index()[text] = number;
    return number;
}

const ObjectRecord& thing_record(int number) {
    static const ObjectRecord none;
    const Entry* e = entry_of(number);
    return e ? e->record : none;
}

Building thing_object(const ObjectRecord& r, int x, int y) {
    Building b;
    b.kind = r.name;
    b.x = x, b.y = y, b.w = r.w, b.h = r.h;
    b.thing = register_thing(r);
    return b;
}

int thing_reach(const ObjectRecord& r, int tile) {
    const Entry* e = entry_of(register_thing(r));
    return scale_of(tile).px(e ? e->def.info.reach : kWidestReach);
}

Image draw_thing(const ObjectRecord& r, const Tint& tint, uint64_t seed, int weather, int frame, int tile) {
    Building b = thing_object(r);
    b.seed = seed ? seed : 1;
    return draw_object(b, tint, 0, weather, frame, tile);
}

bool thing_moves(const ObjectRecord& r) {
    for (const ThingLine& l : r.lines)
        if (l.word == "moves" || (l.word == "glow" && l.kind == "fire")) return true;
    return false;
}

// ------------------------------------------------------- the hard limits --

namespace {
std::vector<ThingFault> measured_faults_of(const ObjectRecord& r);
}

std::vector<ThingFault> thing_faults(const ObjectRecord& r) {
    // (a record is measured once: its faults are kept by its text)
    static std::mutex lock;
    static std::map<std::string, std::vector<ThingFault>> known;
    const std::string text = write_record(r);
    {
        const std::lock_guard<std::mutex> hold(lock);
        const auto found = known.find(text);
        if (found != known.end()) return found->second;
    }
    const std::vector<ThingFault> out = measured_faults_of(r);
    const std::lock_guard<std::mutex> hold(lock);
    if (known.size() >= 65536) known.clear();
    known[text] = out;
    return out;
}

namespace {

std::vector<ThingFault> measured_faults_of(const ObjectRecord& r) {
    std::vector<ThingFault> out;
    // a hand-made kind, opened: on a ground that kind may have
    if (const ObjectDef* made = made_def(r)) {
        const ObjectKind& k = made->info;
        if (r.w < k.min_w || r.w > k.max_w || r.h < k.min_h || r.h > k.max_h)
            out.push_back({ThingFault::ground, 32,
                           "a " + std::string(k.name) + " stands on " + std::to_string(k.min_w) + " x " + std::to_string(k.min_h) + " to " + std::to_string(k.max_w) + " x " +
                               std::to_string(k.max_h) + " tiles, and the ground is " + std::to_string(r.w) + " x " + std::to_string(r.h),
                           -1});
        return out;
    }
    for (const int tile : {16, 24, 32}) {
        const Scale S = scale_of(tile);
        const int W = S.T * r.w, H = S.T * r.h, widest = S.px(kWidestReach), shadow_room = building_reach(tile);
        const Measured m = measure(r, tile, widest + S.T);
        if (!m.any) {
            out.push_back({ThingFault::empty, tile, "it draws nothing", -1});
            continue;
        }
        const int far = beyond(m, W, H, false), shade = beyond(m, W, H, true);
        if (far > widest || m.clipped)
            out.push_back({ThingFault::reach, tile, "it is drawn " + std::to_string(far) + " pixels beyond its ground, and a map allows " + std::to_string(widest), -1});
        if (shade > shadow_room)
            out.push_back({ThingFault::shadow, tile, "its shadow falls " + std::to_string(shade) + " pixels beyond its ground, and a map allows " + std::to_string(shadow_room), -1});
        int nth = 0;
        for (const building_detail::Placed& sp : m.built.spots) {
            if (sp.hangs) continue;
            const ThingLine& l = r.lines[static_cast<std::size_t>(sp.line)];
            if (sp.carrier < 0) {
                nth = 1;
                bool on = !sp.feet.empty();
                for (const Rect& f : sp.feet) on = on && f.x0 >= -0.01 && f.x1 <= W + 0.01 && f.y0 >= -H - 0.01 && f.y1 <= H + 0.01;
                if (!on) out.push_back({ThingFault::ground, tile, "its foot (a " + l.kind + ") stands beyond its ground of " + std::to_string(r.w) + " x " + std::to_string(r.h) + " tiles", sp.line});
                continue;
            }
            ++nth;
            if (sp.floats) continue;
            const building_detail::Placed& under = m.built.spots[static_cast<std::size_t>(sp.carrier)];
            bool touches = false;
            for (const Rect& f : sp.feet)
                for (const Rect& t : under.tops) {
                    const double ox = std::min(f.x1, t.x1) - std::max(f.x0, t.x0), oy = std::min(f.y1, t.y1) - std::max(f.y0, t.y0);
                    if (ox >= std::min({1.0, f.x1 - f.x0, t.x1 - t.x0}) - 1e-9 && oy >= std::min({1.0, f.y1 - f.y0, t.y1 - t.y0}) - 1e-9) touches = true;
                }
            if (!touches)
                out.push_back({ThingFault::touch, tile,
                               "its " + ordinal(nth) + " part (a " + l.kind + ") touches nothing of the " + r.lines[static_cast<std::size_t>(under.line)].kind +
                                   " that carries it: move it back, or say `floats`",
                               sp.line});
        }
    }
    return out;
}

}  // namespace

std::string thing_build(const ObjectRecord& r) {
    const Plan plan = plan_of(r);
    if (plan.made >= 0) {
        // a hand-made kind: the kind and the choices its record makes; a machine, the body and the top its grammar takes
        // most often
        const ThingLine& m = r.lines[static_cast<std::size_t>(plan.made)];
        std::string s = "made " + m.kind;
        for (const BuildingChoice& c : object_choices(m.kind)) {
            const int v = m.has(c.key) ? static_cast<int>(m.number(c.key)) : 0;
            if (v > 0 && v <= static_cast<int>(c.values.size())) s += std::string(" ") + c.key + ":" + c.values[static_cast<std::size_t>(v - 1)];
        }
        for (const ThingLine& l : r.lines) {
            if (l.word != "machine" || (l.kind != "volumes" && l.kind != "tops")) continue;
            std::string most;
            double weight = 0;
            for (const auto& [key, value] : l.numbers)
                if (value > weight) weight = value, most = key;
            if (!most.empty()) s += " " + most;
        }
        return s;
    }
    std::string s;
    for (std::size_t st = 0; st < plan.stacks.size(); ++st) {
        if (st > 0) s += " |";
        for (int n = plan.stacks[st].node; n >= 0; n = plan.nodes[static_cast<std::size_t>(n)].child) {
            const Node& node = plan.nodes[static_cast<std::size_t>(n)];
            for (const Piece& p : node.parts) s += (s.empty() ? "" : " ") + r.lines[static_cast<std::size_t>(p.line)].kind;
            if (node.child >= 0) s += " <" + std::to_string(static_cast<int>(r.lines[static_cast<std::size_t>(node.fork)].number("count")));
        }
    }
    for (const ArmPlan& a : plan.arms) {
        s += a.line < 0 ? " +beam:" : (a.parent >= 0 ? " ++" : " +") + r.lines[static_cast<std::size_t>(a.line)].kind + ":";
        for (const HangStack& h : a.hung)
            for (const Piece& p : h.parts) s += " " + r.lines[static_cast<std::size_t>(p.line)].kind;
    }
    for (const JoinPlan& j : plan.joins) {
        s += " =" + r.lines[static_cast<std::size_t>(j.line)].kind;
        for (const HangStack& h : j.hung)
            for (const Piece& p : h.parts) s += " " + r.lines[static_cast<std::size_t>(p.line)].kind;
    }
    if (plan.group >= 0) {
        const ThingLine& g = r.lines[static_cast<std::size_t>(plan.group)];
        if (g.number("count") > 1) s += " x" + std::to_string(static_cast<int>(g.number("count"))) + " " + g.kind;
    }
    return s;
}

int thing_lights(const ObjectRecord& r) {
    const Plan plan = plan_of(r);
    int lights = 0;
    const auto count = [&](const Piece& p, int times) {
        for (const int i : p.dress) {
            const ThingLine& l = r.lines[static_cast<std::size_t>(i)];
            if (l.word == "glow" || (l.word == "screen") || (l.word == "bank")) lights += times;
        }
        const ThingLine& part = r.lines[static_cast<std::size_t>(p.line)];
        if (part.kind == "flame" || part.kind == "spark") lights += times;
    };
    for (const Node& n : plan.nodes)
        for (const Piece& p : n.parts) count(p, 1);
    for (const ArmPlan& a : plan.arms)
        for (const HangStack& h : a.hung)
            for (const Piece& p : h.parts) count(p, a.line >= 0 && r.lines[static_cast<std::size_t>(a.line)].form == "both" ? 2 : 1);
    for (const JoinPlan& j : plan.joins)
        for (const HangStack& h : j.hung)
            for (const Piece& p : h.parts) count(p, 1);
    const int members = plan.group >= 0 ? static_cast<int>(r.lines[static_cast<std::size_t>(plan.group)].number("count")) : 1;
    // (a made kind: its light is its own)
    if (plan.made >= 0) {
        const std::string& k = r.lines[static_cast<std::size_t>(plan.made)].kind;
        return k == "lamp" || k == "console" || k == "rack" || k == "antenna" || k == "coil" ? 1 : 0;
    }
    return lights * members;
}

}  // namespace spritegen::tiles
