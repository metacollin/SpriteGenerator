// Tile generator: things of records (see craft.hpp): how a record is built
// of solids and dressed, the hard limits measured on what is drawn, and the
// registry by which a thing is a kind of object.
//
// A thing is designed whole for its ground. Its axis stands in the middle of
// its ground across and, as the hand-made lamp does, half way down the front
// half of it (further back if the thing is too deep for that). Lengths of a
// record are metres; here they become pixels of the tile size at hand, and
// every part is snapped to whole pixels so that it is crisp at each size: a
// width to an even number of pixels (so that it is its own mirror image about
// the axis) or, below a pixel and a half, to one pixel; a height to a whole
// number of rows, one at least. So nothing is thinner than a pixel.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/craft.hpp"

namespace spritegen::tiles {

namespace building_detail {

namespace {

int cell(double v) { return static_cast<int>(std::floor(v)); }

// The flicker of a flame and the hum of a bulb in the loop: a tone more or less in some frames.
const int kFlicker[kSmokeFrames] = {0, 0, 1, 0, 0, -1, 0, 0};
const int kHum[kSmokeFrames] = {0, 0, 0, 0, 1, 0, 0, 0};

// ------------------------------------------------------------ materials --

enum Material : int { boards, staves, wicker, clay, stone, masonry, iron, plates, copper, brass, glass, cloth, coat };

struct Stuff {
    int material = stone;
    uint8_t ink = kOchre;  // of a coat, and of cloth
};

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

Stuff stuff_of(std::string_view of, const ObjectRecord& r) {
    const std::vector<const char*>& names = thing_materials();
    for (std::size_t k = 0; k < names.size(); ++k)
        if (of == names[k]) return Stuff{static_cast<int>(k), paint_ink(r.paint)};
    if (of == "paint") return Stuff{coat, paint_ink(r.paint)};
    if (of == "trim") return Stuff{coat, paint_ink(r.trim)};
    return Stuff{coat, paint_ink(of)};
}

// What a skin knows of the thing it paints.
struct Env {
    Scale S;
    Look look;
    uint64_t id = 1;
    Projection V;
};

// A material at a point of a part: fu across its front from its west edge and fv up from its foot, in pixels; on a top,
// fv is the rows of the screen down from its north edge. `round`: the side of a round part (f.u runs round it).
Paint material_at(const Env& E, const Stuff& m, const Surf& f, double fu, double fv, bool round) {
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
            const int fold = S.pick(3, 4, 5);
            int tone = band - (!top && floor_mod(u, fold) == fold - 1 ? 1 : 0);
            if (look.weather >= 2 && speck % 7 == 0) tone += 1;  // faded
            return Paint{m.ink, tone};
        }
        default:
            return Paint{m.ink, band};
    }
}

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
std::shared_ptr<const std::vector<uint8_t>> automaton(int n, int rule, int start, bool free, int from, int rows) {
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

// ---------------------------------------------------------------- dress --

using Cells = std::shared_ptr<const std::vector<uint8_t>>;

struct DressSet {
    struct Band {
        double v0, v1;
        Stuff of;
    };
    struct Studs {
        int v, pitch, size;
        Stuff of;
    };
    struct Frieze {
        double v0, v1, x0;  // its rows; the west edge of its first cell
        int c, n, rows;     // the size of a cell, the cells across, the rows of cells
        Cells live;
        Stuff of;
    };
    struct Panel {
        int kind;  // 0 panel, 1 louvres, 2 hatch, 3 seam
        int cols, rows;
        Cells live;  // empty: every cell
    };
    struct Glow {
        int kind;  // 0 slot, 1 band, 2 pane, 3 whole, 4 fire
        double u0, u1, v0, v1;
        uint8_t ink;
    };
    struct Mark {
        int kind;  // 0 arrow, 1 bars, 2 glyph
        int way;   // an arrow: 1 east, -1 west
        int count;
        int c, n;  // a glyph: the size of a cell, the cells a side
        Cells live;
        Stuff of;
    };
    std::vector<Band> bands;
    std::vector<Studs> studs;
    std::vector<Frieze> friezes, patterns;
    std::vector<Panel> panels;
    std::vector<Glow> glows;
    std::vector<Mark> marks;
};

// A part as its skin sees it.
struct PartSkin {
    Env E;
    Stuff of;
    double x0 = 0, w = 1;      // its west edge and its width, at its widest
    double back = 0;           // its north edge on the ground
    double z0 = 0, h = 1;
    bool round = false;
    double cx = 0, cy = 0;     // its axis
    double rim = 0;            // a round top: its radius (0: no rim is drawn)
    double mouth = 0;          // the radius of its mouth, if it is open above
    bool fire = false;         // embers on its top
    bool lid = false;          // nothing of its dress but its material (a plate of a cage, a link)
    std::shared_ptr<const DressSet> dress;
};

Paint glow_at(const Env& E, uint8_t ink, int kind, const Surf& f, double rel) {
    if (!E.look.dusk) {
        // by day: glass shows the sky; a slot, a band and embers are dim
        if (kind == 2 || kind == 3) return Paint{kSky, f.band >= 6 || rel > 0.6 ? 7 : 5};
        return Paint{ink, 5};
    }
    const int move = ink == kLamp ? kFlicker[E.look.frame] : ink == kBulb ? kHum[E.look.frame] : 0;
    return Paint{ink, std::clamp(7 + move - (rel < 1.0 / 3 && (kind == 2 || kind == 3) ? 1 : 0), 0, 8)};
}

Paint part_paint(const PartSkin& P, const Surf& f) {
    const Env& E = P.E;
    const Scale& S = E.S;
    const bool top = f.face == Face::top;
    const double fu = f.p.x - P.x0, fv = f.p.z - P.z0;
    const DressSet* D = P.lid ? nullptr : P.dress.get();
    if (f.face == Face::inside) {
        Paint in = material_at(E, P.of, f, fu, fv, true);
        in.tone = std::min(in.tone, 3) - 1;
        return in;
    }
    if (D)
        for (const DressSet::Glow& g : D->glows)
            if (g.kind == 3) return glow_at(E, g.ink, 3, f, top ? 1.0 : fv / std::max(1.0, P.h));
    if (top) {
        const double ex = f.p.x - P.cx, ey = f.p.y - P.cy;
        const bool in_mouth = P.mouth > 0 && ex * ex + ey * ey < P.mouth * P.mouth;
        if (P.fire && (in_mouth || P.mouth <= 0)) {
            // embers: a bed of coals, mottled; by day mostly ash
            const uint64_t h = hash3(E.id ^ 0xf1ull, cell(ex) + 64, cell(E.V.rows_back(ey)) * 8 + (E.look.dusk ? E.look.frame / 2 : 0));
            if (!E.look.dusk) return h % 3 == 0 ? Paint{kCrimson, 5} : Paint{kSoot, 3};
            return h % 3 == 0 ? Paint{kLamp, 7} : Paint{kCrimson, 6 + static_cast<int>(h % 2)};
        }
        if (in_mouth) {
            Paint in = material_at(E, P.of, f, fu, 0, false);
            in.tone = 2;
            return in;
        }
        if (E.look.snowy) return Paint{kSnow, 7};
        Paint p = material_at(E, P.of, f, fu, E.V.rows_back(f.p.y - P.back), false);
        // the rim of a round top, lit
        if (P.rim >= 3 && P.of.material != glass && on_rim(E.V, ex, ey, P.rim, 1.0)) p.tone += 1;
        return p;
    }
    if (D) {
        for (const DressSet::Glow& g : D->glows) {
            if (g.kind == 4) continue;
            if (fv < g.v0 || fv >= g.v1) continue;
            if (g.kind != 1 && (fu < g.u0 || fu >= g.u1)) continue;
            return glow_at(E, g.ink, g.kind, f, (fv - g.v0) / std::max(1.0, g.v1 - g.v0));
        }
        for (const DressSet::Mark& m : D->marks) {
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
            }
            if (on) return dress_at(E, m.of, P.of, f, fu, fv, P.round);
        }
        for (const DressSet::Studs& s : D->studs) {
            const int u = cell(fu - P.w / 2 + s.pitch * 64 + s.pitch / 2.0), v = cell(fv);
            if (v >= s.v && v < s.v + s.size && floor_mod(u, s.pitch) < s.size) {
                Paint p = material_at(E, s.of, f, fu, fv, P.round);
                p.tone = std::max(p.tone + 2, 6);
                return p;
            }
        }
        for (const DressSet::Band& b : D->bands)
            if (fv >= b.v0 && fv < b.v1) {
                Paint p = dress_at(E, b.of, P.of, f, fu, fv - b.v0, P.round);
                if (b.v1 - b.v0 >= 2 && fv >= b.v1 - 1) p.tone += 1;  // the lit top of a hoop
                return p;
            }
        for (const std::vector<DressSet::Frieze>* list : {&D->friezes, &D->patterns})
            for (const DressSet::Frieze& z : *list) {
                if (fv < z.v0 || fv >= z.v1 || fu < z.x0) continue;
                const int col = cell((fu - z.x0) / z.c), row = cell((z.v1 - 1e-9 - fv) / z.c);
                if (col < 0 || col >= z.n || row < 0 || row >= z.rows) continue;
                if ((*z.live)[static_cast<std::size_t>(row) * static_cast<std::size_t>(z.n) + static_cast<std::size_t>(col)]) return dress_at(E, z.of, P.of, f, fu, fv, P.round);
            }
    }
    Paint p = material_at(E, P.of, f, fu, fv, P.round);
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

struct Piece {
    int line = -1;           // of the record
    std::vector<int> dress;  // the lines that dress it
};
struct ArmPlan {
    int line = -1;  // the arm; -1: the beam of a frame
    int on = 0;     // the piece of the stack that holds it
    std::vector<Piece> hung;
};
struct Plan {
    std::vector<Piece> stack;
    std::vector<ArmPlan> arms;
    int group = -1;
};

Plan plan_of(const ObjectRecord& r) {
    Plan plan;
    int where = 0;        // what the next dress line dresses: 1 the last of the stack, 2 the last that hangs
    bool frame = false;   // the last of the stack is a frame that nothing hangs from yet
    for (int i = 0; i < static_cast<int>(r.lines.size()); ++i) {
        const ThingLine& l = r.lines[static_cast<std::size_t>(i)];
        if (l.word == "group") {
            plan.group = i;
        } else if (l.word == "part") {
            plan.stack.push_back(Piece{i, {}});
            where = 1;
            frame = l.kind == "frame";
        } else if (l.word == "arm") {
            if (plan.stack.empty()) continue;
            plan.arms.push_back(ArmPlan{i, static_cast<int>(plan.stack.size()) - 1, {}});
            where = 0;
            frame = false;
        } else if (l.word == "hangs") {
            if (frame) {
                plan.arms.push_back(ArmPlan{-1, static_cast<int>(plan.stack.size()) - 1, {}});
                frame = false;
            }
            if (plan.arms.empty()) continue;
            plan.arms.back().hung.push_back(Piece{i, {}});
            where = 2;
        } else if (where == 1) {
            plan.stack.back().dress.push_back(i);
        } else if (where == 2) {
            plan.arms.back().hung.back().dress.push_back(i);
        }
    }
    return plan;
}

// ------------------------------------------------------------ what is built --

struct Rect {
    double x0, x1, y0, y1;
};

// A part as it was built: where it is, and where it touches what is below and above it.
struct Placed {
    int line = -1;
    bool hangs = false, floats = false;
    int carrier = -1;  // the spot it stands on; -1: the ground
    double cx = 0, cy = 0, z0 = 0, z1 = 0, w = 0;
    std::vector<Rect> feet, tops;
    Profile half;  // half its width at a height above its foot
};

struct Flame {
    V3 mouth;
    double r = 1;
    uint8_t ink = kLamp;
    uint64_t id = 1;
};

struct Built {
    std::vector<Placed> spots;
    std::vector<Flame> flames;
    int lights = 0;
    bool flickers = false;  // a light that moves at dusk
};

class Builder {
public:
    Builder(const Scale& S, Solids& so, const ObjectRecord& r, const Look& look, Built& out)
        : S_(S), so_(so), r_(r), look_(look), out_(out), T_(S.T), W_(static_cast<double>(S.T) * r.w), Y_(static_cast<double>(S.T) * r.h), plan_(plan_of(r)) {
        env_.S = S;
        env_.look = look;
        env_.id = look.seed;
        env_.V = so.view();
    }

    void build() {
        // the members of its group: where each stands, and how large
        struct Member {
            double dx, dy, scale;
        };
        std::vector<Member> members;
        if (plan_.group >= 0) {
            const ThingLine& g = line(plan_.group);
            const int n = static_cast<int>(g.number("count"));
            const double spread = g.number("spread") * T_, fall = g.number("fall");
            static const int kStep[8] = {1, 1, 1, 2, 3, 2, 5, 3};
            for (int k = 0; k < n; ++k) {
                double dx = 0, dy = 0;
                if (g.kind == "row") {
                    dx = (k - (n - 1) / 2.0) * spread;
                } else if (g.kind == "ring") {
                    dx = n > 1 ? spread * detmath::cos_turns((k + 0.5) / n + 0.25) : 0;
                    dy = n > 1 ? spread * detmath::sin_turns((k + 0.5) / n + 0.25) : 0;
                } else {
                    // a cluster: a spiral outward from the first, by the golden angle
                    const double rad = n > 1 ? spread * std::sqrt(static_cast<double>(k) / (n - 1)) : 0;
                    dx = rad * detmath::cos_turns(k * 0.381966 + 0.15);
                    dy = rad * detmath::sin_turns(k * 0.381966 + 0.15);
                }
                const double t = n > 1 ? static_cast<double>(floor_mod(k * kStep[n], n)) / (n - 1) : 0;
                members.push_back({std::round(dx), std::round(dy), 1 - fall * t});
            }
        } else {
            members.push_back({0, 0, 1});
        }
        // the axis: in the middle across; half way down the front half of the ground, or as far back as the deepest
        // part and the group need to stand on the ground
        double deepest = 0;
        for (const Piece& p : plan_.stack) deepest = std::max(deepest, depth_of(line(p.line)));
        double front = 0;
        for (const Member& m : members) front = std::max(front, m.dy + m.scale * deepest / 2);
        const double ax = std::round(W_ / 2), ay = std::round(std::min(T_ / 2, Y_ - front));
        for (std::size_t k = 0; k < members.size(); ++k) stack_at(ax + members[k].dx, ay + members[k].dy, members[k].scale, static_cast<int>(k));
    }

private:
    const ThingLine& line(int i) const { return r_.lines[static_cast<std::size_t>(i)]; }
    // a width: an even number of pixels, or one
    double even(double metres) const {
        const double v = metres * T_;
        return v < 1.5 ? 1.0 : 2.0 * std::max(1.0, std::round(v / 2));
    }
    // a height or a thickness: whole pixels, one at least
    double whole(double metres) const { return std::max(1.0, std::round(metres * T_)); }
    // where a part of that width has its middle: on a pixel's edge, or (one pixel wide) on its middle
    static double centre(double cx, double w) { return w < 1.5 ? std::floor(cx) + 0.5 : std::round(cx); }

    // how deep a part stands on the ground, in pixels (to place the axis)
    double depth_of(const ThingLine& l) const {
        const std::string& k = l.kind;
        if (k == "frame" || k == "board" || k == "banner") return 2;
        if (k == "ring") return whole(l.number("deep"));
        const double deep = (k == "block" || k == "slab" || k == "taper" || k == "cap") ? l.number("deep") : 0;
        return even(deep > 0 ? deep : l.number("wide"));
    }

    std::shared_ptr<const DressSet> dress_of(const std::vector<int>& lines, double w, double h, double sc) {
        auto D = std::make_shared<DressSet>();
        const int W = cell(w), H = cell(h);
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
                DressSet::Frieze z{v0, v0 + fh, std::floor((w - n * c) / 2), c, n, rows, automaton(n, rule, start, l.free, all ? 0 : n / 2, rows), of};
                (all ? D->patterns : D->friezes).push_back(z);
            } else if (l.word == "panel") {
                const int c = std::max(2, static_cast<int>(std::round(l.number("cell") * T_ * sc))), cols = std::max(1, static_cast<int>(std::lround(w / c))), rows = std::max(1, static_cast<int>(std::lround(h / c)));
                const int kind = l.kind == "panel" ? 0 : l.kind == "louvres" ? 1 : l.kind == "hatch" ? 2 : 3;
                D->panels.push_back({kind, cols, rows, rule >= 0 ? automaton(cols, rule, start, l.free, 0, rows) : nullptr});
            } else if (l.word == "glow") {
                const uint8_t ink = light_ink(l.of);
                const double tall = l.number("tall"), wide = l.number("wide"), m = S_.pick(1, 1, 2);
                DressSet::Glow g{0, 0, w, 0, h, ink};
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
                D->marks.push_back(k);
            }
        }
        return D;
    }

    // One stack of the group, on the ground at (gx, gy), `sc` times its size.
    void stack_at(double gx, double gy, double sc, int member) {
        std::vector<int> mine;  // the spots of its stack, by piece
        double z = 0, ax = gx;
        for (std::size_t i = 0; i < plan_.stack.size(); ++i) {
            const Piece& piece = plan_.stack[i];
            const ThingLine& l = line(piece.line);
            ax += std::round(l.number("aside") * T_ * sc);
            // (a gap of two pixels at the least: one closes under the outlines of the two parts)
            const double gap = l.number("floats") > 0 && i > 0 ? std::max(2.0, whole(l.number("floats") * sc)) : 0;
            z += gap;
            const uint64_t id = hash3(look_.seed, member * 64 + static_cast<int>(i), 0x51);
            Placed sp = emit(l, piece.dress, ax + std::round(r_.lean * z), gy, z, false, sc, id);
            sp.floats = gap > 0;
            sp.carrier = i > 0 ? mine.back() : -1;
            z = sp.z1;
            mine.push_back(static_cast<int>(out_.spots.size()));
            out_.spots.push_back(std::move(sp));
        }
        for (std::size_t a = 0; a < plan_.arms.size(); ++a) {
            const ArmPlan& arm = plan_.arms[a];
            const Placed on = out_.spots[static_cast<std::size_t>(mine[static_cast<std::size_t>(arm.on)])];
            const uint64_t id = hash3(look_.seed, member * 64 + static_cast<int>(a), 0xa2);
            if (arm.line < 0) {
                // from the beam of a frame: a link, then what hangs
                const double t = whole(line(on.line).number("thick") * sc);
                hang(arm, on.cx, on.cy, on.z1 - t, S_.pick(1.0, 2.0, 2.0), stuff_of(line(on.line).of, r_), sc, id, 1);
                continue;
            }
            const ThingLine& l = line(arm.line);
            for (const int dir : {1, -1}) {
                if ((dir > 0 && l.form == "west") || (dir < 0 && l.form.empty()) || (dir < 0 && l.form == "east")) continue;
                arm_at(arm, on, dir, sc, id);
            }
        }
    }

    PartSkin skin_base(const Stuff& of, double cx, double cy, double w, double d, double z0, double h, uint64_t id) const {
        PartSkin P;
        P.E = env_;
        P.E.id = id;
        P.of = of;
        P.x0 = cx - w / 2, P.w = w, P.back = cy - d / 2, P.z0 = z0, P.h = h, P.cx = cx, P.cy = cy;
        return P;
    }

    // An arm from the spot `on`, to the east (dir 1) or the west (-1), and what hangs from it.
    void arm_at(const ArmPlan& arm, const Placed& on, int dir, double sc, uint64_t id) {
        const ThingLine& l = line(arm.line);
        const Stuff of = stuff_of(l.of, r_);
        const double t = whole(l.number("thick") * sc), rr = std::max(0.6, t / 2), len = std::max(2.0, std::round(l.number("long") * T_ * sc));
        const double h = on.z1 - on.z0, za = on.z0 + std::round(l.number("at") * std::max(0.0, h - t)) + t / 2;
        const double rp = on.half ? on.half(za - on.z0) : on.w / 2;
        PartSkin P = skin_base(of, on.cx, on.cy, 2 * len, 2, za - t / 2, t, id);
        P.lid = true;
        const Skin skin = skin_of(P);
        double ex = 0, ez = 0;  // where it ends: what hangs, hangs from here
        if (l.kind == "crook") {
            // up from the top of the part and over, half an ellipse of rods
            const double rise = std::max(1.0, std::round(l.number("rise") * T_ * sc));
            const int n = std::max(6, static_cast<int>(len + rise) / 2);
            V3 a{on.cx, on.cy, on.z1 - 0.5};
            for (int k = 1; k <= n; ++k) {
                const double turn = 0.5 * k / n;
                const V3 b{on.cx + dir * (len / 2) * (1 - detmath::cos_turns(turn)), on.cy, on.z1 - 0.5 + rise * detmath::sin_turns(turn)};
                so_.rod(a, b, rr, skin);
                a = b;
            }
            ex = on.cx + dir * len, ez = on.z1 - 0.5;
        } else {
            ex = on.cx + dir * (rp + len), ez = za;
            so_.lying(V3{on.cx, on.cy, za}, V3{ex, on.cy, za}, rr, skin);
            if (l.kind == "bracket") {
                // its strut, from the part below the arm out to it
                const double low = std::max(on.z0, za - std::round(0.6 * len));
                so_.rod(V3{on.cx + dir * rp, on.cy, low}, V3{on.cx + dir * (rp + std::round(0.7 * len)), on.cy, za}, rr, skin);
            }
        }
        // what hangs, hangs from its end; or, from a straight arm or a bracket, from a point along it
        if (l.kind != "crook") ex = on.cx + dir * (rp + std::round(len * l.number("along")));
        const double hx = dir > 0 ? std::floor(ex) : std::ceil(ex);
        hang(arm, hx, on.cy, ez - rr, std::round(l.number("drop") * T_ * sc), of, sc, hash3(id, dir, 3), dir);
    }

    // What hangs from (x, y, z): a link of `drop` pixels, then the parts, each under the last.
    void hang(const ArmPlan& arm, double x, double y, double z, double drop, const Stuff& of, double sc, uint64_t id, int dir) {
        if (arm.hung.empty()) return;
        if (drop > 0) {
            PartSkin P = skin_base(of, x, y, 1, 1, z - drop, drop, id);
            P.lid = true;
            const double x0 = dir > 0 ? x - 1 : x;
            so_.box(V3{x0, y - 0.5, z - drop}, V3{x0 + 1, y + 0.5, z + 0.5}, skin_of(P));
        }
        double top = z - drop;
        for (std::size_t i = 0; i < arm.hung.size(); ++i) {
            const Piece& piece = arm.hung[i];
            Placed sp = emit(line(piece.line), piece.dress, x, y, top, true, sc, hash3(id, static_cast<int>(i), 0x77));
            sp.hangs = true;
            top = sp.z0;
            out_.spots.push_back(std::move(sp));
        }
    }

    // A part with its axis at (cx, cy): standing on z, or (hang) hanging from z.
    Placed emit(const ThingLine& l, const std::vector<int>& dress, double cx, double cy, double z, bool hangs, double sc, uint64_t id) {
        const std::string& k = l.kind;
        const Stuff of = stuff_of(l.of, r_);
        const bool ring = k == "ring";
        double w = even(l.number("wide") * sc);
        double h = ring ? std::max(2.0, w) : whole(l.number("tall") * sc);
        if (ring) w = h;
        const double deep = (k == "block" || k == "slab" || k == "taper" || k == "cap") ? l.number("deep") : 0;
        double d = deep > 0 ? even(deep * sc) : w;
        const double z0 = hangs ? z - h : z, z1 = z0 + h;
        cx = centre(cx, w);
        Placed sp;
        sp.line = static_cast<int>(&l - r_.lines.data());
        sp.cx = cx, sp.cy = cy, sp.z0 = z0, sp.z1 = z1, sp.w = w;
        const auto rect = [&](double hw, double hd) { return Rect{cx - hw, cx + hw, cy - hd, cy + hd}; };
        PartSkin P = skin_base(of, cx, cy, w, d, z0, h, id);
        P.dress = dress_of(dress, w, h, sc);
        const DressSet& D = *P.dress;
        const DressSet::Glow* fire = nullptr;
        const DressSet::Glow* core = nullptr;
        for (const DressSet::Glow& g : D.glows) {
            if (g.kind == 4) fire = &g;
            if (g.kind == 2 || g.kind == 3) core = &g;
            ++out_.lights;
            if (g.ink == kLamp || g.ink == kBulb || g.kind == 4) out_.flickers = true;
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
                const double period = points ? std::max(2.0, even(0.14 * sc)) : std::max(4.0, even(0.26 * sc)), amp = points ? period / 2 : std::max(1.0, period / 4);
                const double x0 = cx - w / 2;
                const auto cut = [=](double x, double zz) {
                    const double u = (x - x0) / period, fr = u - std::floor(u);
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
            if (k == "post" && r_.lean != 0 && !hangs) {
                // a post of a stack that leans, leans
                const double dx = std::round(r_.lean * z1) - std::round(r_.lean * z0);
                so_.rod(V3{cx, cy, z0}, V3{cx + dx, cy, z1}, std::max(0.6, r), skin_of(P));
                sp.tops = {Rect{cx + dx - r, cx + dx + r, cy - r, cy + r}};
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
            const int n = static_cast<int>(l.number("bars"));
            const double r = w / 2, t = whole(l.number("thick") * sc), plate = h >= 3 ? 1 : 0;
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
                    const double turn = (i + 0.5) / n;
                    bx = (r - t / 2) * detmath::sin_turns(turn), by = (r - 0.5) * detmath::cos_turns(turn);
                }
                const double x0 = std::clamp(std::floor(cx + bx - t / 2 + 0.5), cx - r, cx + r - t);
                so_.box(V3{x0, cy + by - 0.5, z0 + plate}, V3{x0 + t, cy + by + 0.5, z1 - plate}, skin_of(Q));
            }
            if (core && h - 2 * plate >= 1) {
                PartSkin G = P;
                G.dress = std::make_shared<DressSet>();
                const uint8_t ink = core->ink;
                const double rc = r >= 3 ? r - 1 : std::max(0.6, r - 0.5), zc = z0 + plate, hc = h - 2 * plate;
                const Env E = env_;
                const Skin glow = [=](const Surf& f) { return glow_at(E, ink, 3, f, f.face == Face::top ? 1.0 : (f.p.z - zc) / std::max(1.0, hc)); };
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
        if (fire) out_.flames.push_back(Flame{V3{cx, cy, sp.z1}, std::max(1.0, mouth), fire->ink, id});
        // ---- lugs, handles and rings on its sides
        for (const int i : dress) {
            const ThingLine& g = line(i);
            if (g.word != "lugs") continue;
            const Stuff gof = stuff_of(g.of, r_);
            const double size = std::max(1.0, std::round(g.number("size") * T_ * sc)), zl = z0 + std::round(g.number("at") * (h - 1));
            const double rp = sp.half ? sp.half(zl - z0) : w / 2;
            for (const int dir : {1, -1}) {
                if ((dir > 0 && g.form == "west") || (dir < 0 && g.form == "east")) continue;
                PartSkin Q = skin_base(gof, cx + dir * rp, cy, size, 1, zl, size, hash3(id, dir, i));
                Q.lid = true;
                if (g.kind == "lug") {
                    const double x0 = dir > 0 ? std::floor(cx + rp) - 1 : std::ceil(cx - rp) - size + 1, zb = std::round(zl - size / 2);
                    so_.box(V3{x0, cy - std::max(0.5, size / 2), zb}, V3{x0 + size, cy + std::max(0.5, size / 2), zb + size}, skin_of(Q));
                    continue;
                }
                // a handle: an ear on its side; a ring: a loop that hangs from a lug
                const double R = std::max(1.5, size / 2 + 0.5), band = S_.pick(1.0, 1.0, 1.5), in = std::max(0.5, R - band);
                const double mx = std::round(cx + dir * (rp + R - 1 + (g.kind == "ring" ? 1 : 0))) + (static_cast<int>(2 * R) % 2 ? 0.5 * dir : 0), mz = g.kind == "ring" ? zl - R + 0.5 : zl + 0.5;
                if (g.kind == "ring") {
                    const double x0 = dir > 0 ? std::floor(cx + rp) - 1 : std::ceil(cx - rp) - 1;
                    so_.box(V3{x0, cy - 0.5, zl}, V3{x0 + 2, cy + 0.5, zl + 1}, skin_of(Q));
                }
                const auto gap = [=](double x, double zz) {
                    const double u = x - mx, v = zz - mz;
                    return u * u + v * v < in * in;
                };
                const int shape = so_.lying(V3{mx, cy - 0.5, mz}, V3{mx, cy + 0.5, mz}, R, [=](const Surf& f) -> Paint {
                    if (gap(f.p.x, f.p.z)) return Paint{kAir, 0};
                    return part_paint(Q, f);
                });
                so_.open(shape, [=](const V3& q) { return gap(q.x, q.z); });
            }
        }
        return sp;
    }

    const Scale& S_;
    Solids& so_;
    const ObjectRecord& r_;
    const Look& look_;
    Built& out_;
    Env env_;
    double T_, W_, Y_;
    Plan plan_;
};

// ------------------------------------------------------------- drawing --

// The rows a flame may rise above its mouth, and how many columns it is wide.
void flame_size(const Flame& f, int& columns, int& rows) {
    columns = std::max(1, static_cast<int>(std::lround(2 * f.r * 0.9)));
    rows = std::max(2, static_cast<int>(std::lround(columns * 1.2)) + 1);
}

// The flames of a fire: columns of light over its mouth, as high as an automaton lets each stand in this frame of the
// loop (a generation a frame), highest in the middle; bright at their foot, red at their tips. They are light, not
// solids: no shade falls on them and they cast no shadow.
void flames(Pic& p, const Solids& so, const Flame& f, const Look& look) {
    int n = 1, high = 2;
    flame_size(f, n, high);
    const Projection& V = so.view();
    const int x0 = static_cast<int>(std::floor(f.mouth.x - n / 2.0 + 0.5)), foot = static_cast<int>(std::floor(V.row(f.mouth))) - 1;
    const double depth = V.depth(f.mouth);
    const auto live = automaton(n + 4, 30, static_cast<int>(hash3(f.id, 3, 9) & 0xffff) | 1, true, look.frame, 1);
    const int dim = look.dusk ? 0 : 1;
    for (int x = 0; x < n; ++x) {
        const double off = n > 1 ? std::fabs(x + 0.5 - n / 2.0) / (n / 2.0) : 0;
        const double shape = 1 - detmath::pow(off, 1.5);
        const int h = std::max(1, static_cast<int>(std::lround(high * shape * ((*live)[static_cast<std::size_t>(x + 2)] ? 1.0 : 0.62))));
        for (int k = 0; k < h; ++k) {
            const int px = x0 + x, py = foot - k;
            if (so.depth(px, py) > depth + 0.5) continue;  // behind what stands nearer
            Paint paint{f.ink, 7 - dim};
            if (f.ink == kLamp) paint = k == h - 1 && h > 1 ? Paint{kCrimson, 6 - dim} : (3 * k < h ? Paint{kLamp, 8 - dim} : Paint{kAmber, 7 - dim});
            else paint = k == h - 1 && h > 1 ? Paint{f.ink, 5} : Paint{f.ink, (3 * k < h ? 8 : 7) - dim};
            p.put(px, py, paint.ramp, paint.tone);
        }
    }
}

// Shade, outline and shadow, as finish() gives them to the hand-made kinds; what glows is lit from within: no shade
// falls on it and no outline darkens it.
void finish_thing(Solids& so) {
    Pic& p = so.pic();
    const Canvas before = p.c;
    so.shade(0, so.count());
    so.outline(0, so.count());
    for (std::size_t i = 0; i < p.c.px.size(); ++i)
        if (glows(before.px[i].ramp)) p.c.px[i] = before.px[i];
    so.shadow(0, so.count(), kThingShade, kThingShade2);
}

Built build_thing(const Scale& S, Pic& p, const ObjectRecord& r, const Projection& view, const Look& look) {
    Solids so(p, view);
    Built built;
    Builder(S, so, r, look, built).build();
    finish_thing(so);
    for (const Flame& f : built.flames) flames(p, so, f, look);
    return built;
}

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
    Pic p(W, H, margin);
    Look look;
    look.dusk = true;
    look.tile = S.T;
    Measured m;
    m.built = build_thing(S, p, r, standing_view(static_cast<double>(H)), look);
    const auto grow = [](bool& any, int& x0, int& y0, int& x1, int& y1, int x, int y) {
        if (!any) x0 = x, y0 = y, x1 = x + 1, y1 = y + 1, any = true;
        x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x + 1), y1 = std::max(y1, y + 1);
    };
    for (int y = -margin; y < H + margin; ++y)
        for (int x = -margin; x < W + margin; ++x) {
            const uint8_t ramp = p.get(x, y).ramp;
            if (ramp == kAir) continue;
            if (x == -margin || y == -margin || x == W + margin - 1 || y == H + margin - 1) m.clipped = true;
            if (stands(ramp)) grow(m.any, m.x0, m.y0, m.x1, m.y1, x, y);
            else grow(m.shadow, m.sx0, m.sy0, m.sx1, m.sy1, x, y);
        }
    // (a flame in another frame of the loop may stand higher than in this one)
    for (const Flame& f : m.built.flames) {
        int n = 1, high = 2;
        flame_size(f, n, high);
        const int fx = static_cast<int>(std::floor(f.mouth.x - n / 2.0 + 0.5)), foot = static_cast<int>(std::floor(standing_view(static_cast<double>(H)).row(f.mouth))) - 1;
        grow(m.any, m.x0, m.y0, m.x1, m.y1, fx, foot - high + 1);
        grow(m.any, m.x0, m.y0, m.x1, m.y1, fx + n - 1, foot);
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
    bool fire = false, flickers = false;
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

void settle_thing(Building&, FeatureRng&) {}

void draw_thing_def(const Scale& S, Pic& p, const Building& b, const Look& look) {
    const Entry* e = entry_of(b.thing);
    if (!e) return;
    build_thing(S, p, e->record, object_view(S, b), look);
}

int height_thing(const Scale& S, const Building& b) {
    const Entry* e = entry_of(b.thing);
    return e ? static_cast<int>(std::ceil(thing_height(e->record) * S.T)) + S.px(4) : 0;
}

bool moves_thing(const Building& b, const Look& look) {
    const Entry* e = entry_of(b.thing);
    return e && (e->fire || (look.dusk && e->flickers));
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
    for (const ThingLine& l : r.lines)
        if (l.word == "glow") {
            if (l.kind == "fire") e.fire = true;
            if (l.of.empty() || l.of == "lamp" || l.of == "bulb") e.flickers = true;
        }
    const int reach = reach_of(r);
    const std::lock_guard<std::mutex> hold(registry_lock());
    const auto found = registry_index().find(text);
    if (found != registry_index().end()) return found->second;
    registry().push_back(std::move(e));
    Entry& mine = registry().back();
    mine.def = ObjectDef{ObjectKind{mine.name.c_str(), r.w, r.h, r.w, r.h, r.w, r.h, reach, mine.note.c_str()}, {}, settle_thing, draw_thing_def, height_thing, moves_thing, nullptr, nullptr};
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
        for (const Placed& sp : m.built.spots) {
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
            const Placed& under = m.built.spots[static_cast<std::size_t>(sp.carrier)];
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
    std::string s;
    for (const Piece& p : plan.stack) s += (s.empty() ? "" : " ") + r.lines[static_cast<std::size_t>(p.line)].kind;
    for (const ArmPlan& a : plan.arms) {
        s += a.line < 0 ? " +beam:" : " +" + r.lines[static_cast<std::size_t>(a.line)].kind + ":";
        for (const Piece& p : a.hung) s += " " + r.lines[static_cast<std::size_t>(p.line)].kind;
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
        for (const int i : p.dress)
            if (r.lines[static_cast<std::size_t>(i)].word == "glow") lights += times;
    };
    for (const Piece& p : plan.stack) count(p, 1);
    for (const ArmPlan& a : plan.arms)
        for (const Piece& p : a.hung) count(p, a.line >= 0 && r.lines[static_cast<std::size_t>(a.line)].form == "both" ? 2 : 1);
    const int members = plan.group >= 0 ? static_cast<int>(r.lines[static_cast<std::size_t>(plan.group)].number("count")) : 1;
    return lights * members;
}

}  // namespace spritegen::tiles
