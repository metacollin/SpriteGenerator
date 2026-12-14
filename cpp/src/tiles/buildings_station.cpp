// Tile generator: the module of a station (see buildings.hpp), a few volumes on
// a plan grown by a grammar, drawn as solids in the view of what stands.
//
// The plan (plan_module) is made in metres from the seed, the rectangle and
// the choices: a main module under a flat roof with a rim and, as the seed
// and the room say, up to three additions: a lower wing at one end, an
// airlock before the door (the main front stands back behind it), a dome on
// the axis of the roof, a mast with a beacon at one end of it. On the roof,
// among them, vents and a hatch, or panels of solar cells tilted to the
// south. The main module's depth is the most of the seed's share that keeps
// everything inside the rectangle on the screen and its shadow inside the
// reach, found an eighth of a metre at a time.
//
// Every surface is plating with its seams laid on it: panels a metre square
// on the walls and on the roofs, a skirt at the foot, pillars at the corners
// that stand out, a band of lights under the rim of the main module whose
// light runs along it in the loop. A front is laid out about its door or its
// middle, as a hall's: places a metre apart, which have windows by a row of
// rule 90 or 150 from a start that is its own mirror image; or its windows
// are one band from end to end. By day their glass is dark; at dusk they are
// lit in the light of its paint, never two alone that are mirror images about
// the door or the middle of their front (there one is put out). The door
// slides, set back in a lit frame over a sill of hazard stripes.
//
// Lengths are in metres in the plan and in pixels of tiles of S.T pixels in
// the drawing; what is a pixel or two at 32 is chosen for each size.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles::building_detail {

namespace {

using Plan = ModulePlan;
using Vol = ModulePlan::Volume;

const double kShadowRoom = kBuildingReach / 32.0 - 0.125;
// The walls of the wing of a module (less than its own, but not below the least).
const double kWingDown = 0.75, kWingLeast = 1.5;
// The numbers of a module's architecture (see architecture.hpp), as the plan and the drawing use them. In the classic
// architecture each is what it was when it was a constant here: the walls of a module of one storey and of two; of its
// airlock (as high as a module of one storey; a quarter higher before a tall one); the band of glass above the door of
// a main front of two storeys (its sill a metre under the top of the walls, its head half a metre).
struct Nums {
    double one, two, airlock_one, airlock_two, band_sill, band_head;
    explicit Nums(int architecture) {
        const ArchitectureRecord::Module& m = architecture_record(architecture).mod;
        one = m.storey, two = m.tall, airlock_one = m.storey, airlock_two = m.storey + 0.25, band_sill = m.tall - 1, band_head = m.tall - 0.5;
    }
};
// The rim round the roof of a volume: how high it stands, how thick it is.
const double kRim = 5.0 / 32, kRimW = 3.0 / 32;
// The least depth of a module and the most; a wing's width at the least; the airlock's width and how far it stands out
// before the main front (which stands back so far).
const double kModuleLeast = 2.0, kModuleMost = 8.0, kWingW = 1.5, kAirlockW = 1.75, kAirlockOut = 0.75;
// The windows: their half width, their sills and heads up from the foot of the front.
const double kWinHalf = 9.0 / 32, kWinSill = 0.5, kWinHead = 1.25;
// The band of lights under the rim of the main front: how far down from the top of its wall, how tall.
const double kBandDown = 3.0 / 32, kBandH = 3.0 / 32;
// The pillars at the corners of a front: how wide, how far they stand out.
const double kPillar = 6.0 / 32;

double down4(double v) { return std::floor(v * 4.0 + 1e-9) / 4.0; }
double down8(double v) { return std::floor(v * 8.0 + 1e-9) / 8.0; }
bool has(const std::vector<int>& parts, int part) { return std::find(parts.begin(), parts.end(), part) != parts.end(); }
int cell(double v) { return static_cast<int>(std::floor(v)); }

// ============================================================ the plan ==

struct Spec {
    int architecture = 0;
    int w = 6, h = 6, storeys = 1, shape = 0, wall = 0;
    std::vector<int> parts;
    int wing_side = 0, mast_side = 0;
    double f[10] = {};
};

std::vector<std::pair<double, double>> spans_of(double x0, double x1, std::vector<std::pair<double, double>> cut) {
    std::sort(cut.begin(), cut.end());
    std::vector<std::pair<double, double>> out;
    double at = x0;
    for (const auto& [a, b] : cut) {
        if (b <= at) continue;
        if (a > at) out.push_back({at, std::min(a, x1)});
        at = std::max(at, b);
        if (at >= x1) break;
    }
    if (at < x1) out.push_back({at, x1});
    out.erase(std::remove_if(out.begin(), out.end(), [](const std::pair<double, double>& s) { return s.second - s.first < 0.75 - 1e-9; }), out.end());
    return out;
}

enum class Fit { ok, no, shadow };

// The highest row of the screen a volume reaches (the back of its rim), in the view V.
double top_row(const Projection& V, const Vol& v) { return V.row(V3{0, v.y0, v.zw + kRim}); }

Fit lay_out(const Spec& s, double squeeze, Plan& P) {
    P = Plan{};
    P.w = s.w, P.h = s.h, P.parts = s.parts;
    P.architecture = s.architecture;
    const Nums K(s.architecture);
    const Projection V = standing_view(s.h);
    const double W = s.w, H = s.h, east = -V.to_light().x, reach = W + kShadowRoom + 1e-9;
    const bool wing = has(s.parts, kWing), airlock = has(s.parts, kAirlock), dome = has(s.parts, kDome), mast = has(s.parts, kMast);
    const double zm = s.storeys >= 2 ? K.two : K.one;
    double left = 0.0625, right = W - 0.0625 - squeeze;
    const double ww = wing ? down4(kWingW + s.f[0]) : 0.0;
    if (wing) (s.wing_side == 0 ? left : right) += s.wing_side == 0 ? ww : -ww;
    const double wm = down4(right - left + 1e-9);
    if (wm < 2.5 - 1e-9 || (wing && wm < 3.0 - 1e-9)) return Fit::no;
    const double mx0 = left, mx1 = left + wm, set = airlock ? kAirlockOut : 0.0, ym1 = H - set;
    const auto main_of = [&](double dm) {
        Vol m;
        m.role = Plan::main;
        m.x0 = mx0, m.x1 = mx1, m.y1 = ym1, m.y0 = ym1 - dm, m.zw = zm;
        return m;
    };
    const auto wing_of = [&](const Vol& m) {
        Vol v;
        v.role = Plan::wing;
        v.x0 = s.wing_side == 0 ? mx0 - ww : mx1, v.x1 = v.x0 + ww;
        v.y1 = ym1 - (s.f[1] < 0.5 ? 0.0 : 0.5), v.y0 = v.y1 - std::min(m.y1 - m.y0, std::max(2.0, down8(2.0 + 2.0 * s.f[2])));
        v.zw = std::max(kWingLeast, zm - kWingDown);
        return v;
    };
    const auto airlock_of = [&](const Vol& m) {
        Vol a;
        a.role = Plan::airlock;
        const double wa = std::min(kAirlockW, wm - 0.75), xc = (m.x0 + m.x1) / 2;
        a.x0 = xc - wa / 2, a.x1 = xc + wa / 2, a.y1 = H, a.y0 = ym1 - 0.25;
        a.zw = zm >= K.two ? K.airlock_two : K.airlock_one;
        return a;
    };
    // the dome on the axis of the roof, the mast at an end near the back: their footprints and heights
    const auto dome_of = [&](const Vol& m) {
        Plan::Kit k;
        k.what = Plan::Kit::dome;
        const double r = std::min({0.875, (m.x1 - m.x0) / 4, (m.y1 - m.y0) / 2 - 0.25});
        const double xc = (m.x0 + m.x1) / 2, yc = (m.y0 + m.y1) / 2;
        k.x0 = xc - r, k.x1 = xc + r, k.y0 = yc - r, k.y1 = yc + r, k.h = 0.7 * r;
        return k;
    };
    const auto mast_of = [&](const Vol& m) {
        Plan::Kit k;
        k.what = Plan::Kit::mast;
        const double x = s.mast_side == 0 ? m.x0 + 0.375 : m.x1 - 0.375, y = m.y0 + 0.375;
        k.x0 = x - 0.125, k.x1 = x + 0.125, k.y0 = y - 0.125, k.y1 = y + 0.125;
        // as high as there is room for on the screen, two metres and a half at the most
        k.h = std::min(2.5, down8(V.height_of_rows(V.row(V3{x, y, m.zw})) - 0.25));
        return k;
    };
    struct Trial {
        bool on_screen = true, in_reach = true;
    };
    const auto trial = [&](double dm) {
        Trial r;
        const Vol m = main_of(dm);
        std::vector<Vol> vols = {m};
        if (wing) vols.push_back(wing_of(m));
        if (airlock) vols.push_back(airlock_of(m));
        for (const Vol& v : vols) {
            r.on_screen = r.on_screen && top_row(V, v) >= -1e-9;
            r.in_reach = r.in_reach && v.x1 + east * (v.zw + kRim) <= reach;
        }
        if (dome) {
            const Plan::Kit d = dome_of(m);
            r.on_screen = r.on_screen && d.y1 - d.y0 >= 1.0 - 1e-9 && V.row(V3{0, (d.y0 + d.y1) / 2, m.zw + d.h}) >= -1e-9;
            r.in_reach = r.in_reach && (d.x0 + d.x1) / 2 + east * (m.zw + d.h) <= reach;
        }
        if (mast) {
            const Plan::Kit k = mast_of(m);
            r.on_screen = r.on_screen && k.h >= 1.25 - 1e-9;
            r.in_reach = r.in_reach && k.x1 + east * (m.zw + k.h) <= reach;
        }
        return r;
    };
    const auto fits = [&](double dm) {
        const Trial t = trial(dm);
        return t.on_screen && t.in_reach;
    };
    {
        const Trial least = trial(kModuleLeast);
        if (!least.on_screen) return Fit::no;
        if (!least.in_reach) return Fit::shadow;
    }
    double room = 0;
    while (kModuleLeast + room + 0.125 <= kModuleMost + 1e-9 && fits(kModuleLeast + room + 0.125)) room += 0.125;
    const double dm = kModuleLeast + down8(room * (0.55 + 0.45 * s.f[3]));
    const Vol m = main_of(dm);
    P.volumes.push_back(m);
    if (wing) P.volumes.push_back(wing_of(m));
    if (airlock) P.volumes.push_back(airlock_of(m));
    for (const Vol& v : P.volumes)
        if (v.x0 < -1e-9 || v.x1 > W + 1e-9 || v.y1 > H + 1e-9) return Fit::no;
    P.door = (m.x0 + m.x1) / 2;
    // ---- what stands on the roofs: a dome, a mast; vents and a hatch, or panels of cells, where they leave room
    if (dome) P.kit.push_back(dome_of(m));
    if (mast) P.kit.push_back(mast_of(m));
    const auto clear = [&](double x0, double x1, double y0, double y1) {
        for (const Plan::Kit& k : P.kit)
            if (x0 < k.x1 + 0.25 && k.x0 - 0.25 < x1 && y0 < k.y1 + 0.25 && k.y0 - 0.25 < y1) return false;
        return true;
    };
    const auto on_screen = [&](const Vol& v, double y0, double h) { return V.row(V3{0, y0, v.zw + h}) >= -1e-9; };
    for (std::size_t vi = 0; vi < P.volumes.size(); ++vi) {
        const Vol& v = P.volumes[vi];
        if (v.role == Plan::airlock) continue;
        const int volume = static_cast<int>(vi);
        if (s.shape == 1) {
            // panels of solar cells in rows across the roof, each a metre and a half deep, tilted to the south
            const double rx0 = v.x0 + 0.25, rx1 = v.x1 - 0.25;
            for (double y = v.y0 + 0.25; y + 1.25 <= v.y1 - 0.25 + 1e-9; y += 1.5) {
                // a row from end to end, broken where a dome or a mast stands
                double x = rx0;
                while (x + 0.75 <= rx1 + 1e-9) {
                    double x1 = x;
                    while (x1 + 0.25 <= rx1 + 1e-9 && clear(x, x1 + 0.25, y, y + 1.25)) x1 += 0.25;
                    if (x1 - x >= 0.75 - 1e-9 && on_screen(v, y, 0.375)) {
                        Plan::Kit k;
                        k.what = Plan::Kit::cells, k.volume = volume, k.x0 = x, k.x1 = x1, k.y0 = y, k.y1 = y + 1.25, k.h = 0.375;
                        P.kit.push_back(k);
                    }
                    x = std::max(x1, x) + 0.25;
                }
            }
        } else {
            // vents: one to three boxes of grilles along the back, by the seed; a hatch in the middle of the main roof
            const int vents = v.role == Plan::main ? 1 + static_cast<int>(s.f[4] * 2.99) : 1;
            for (int i = 0; i < vents; ++i) {
                const double vw = 0.625, vd = 0.5;
                const double x = down8(v.x0 + 0.25 + (v.x1 - v.x0 - 0.5 - vw) * (vents == 1 ? s.f[5] : static_cast<double>(i) / (vents - 1)));
                const double y = v.y0 + 0.25 + down8((v.y1 - v.y0 - 0.5 - vd) * s.f[6] * 0.5);
                if (clear(x, x + vw, y, y + vd) && on_screen(v, y, 0.3125)) {
                    Plan::Kit k;
                    k.what = Plan::Kit::vent, k.volume = volume, k.x0 = x, k.x1 = x + vw, k.y0 = y, k.y1 = y + vd, k.h = 0.3125;
                    P.kit.push_back(k);
                }
            }
            if (v.role == Plan::main) {
                const double hw = 0.5, hd = 0.75, xc = P.door + (s.f[7] < 0.5 ? -0.75 : 0.75);
                const double y = (v.y0 + v.y1) / 2 - hd / 2;
                if (xc - hw / 2 > v.x0 + 0.25 && xc + hw / 2 < v.x1 - 0.25 && clear(xc - hw / 2, xc + hw / 2, y, y + hd)) {
                    Plan::Kit k;
                    k.what = Plan::Kit::hatch, k.volume = volume, k.x0 = xc - hw / 2, k.x1 = xc + hw / 2, k.y0 = y, k.y1 = y + hd, k.h = 0.0625;
                    P.kit.push_back(k);
                }
            }
        }
    }
    // ---- the fronts: the door's first
    int airlock_volume = -1;
    for (std::size_t k = 0; k < P.volumes.size(); ++k)
        if (P.volumes[k].role == Plan::airlock) airlock_volume = static_cast<int>(k);
    const auto add_front = [&](int volume, double x0, double x1, double axis, bool door) {
        Plan::Front f;
        f.volume = volume, f.x0 = x0, f.x1 = x1, f.axis = axis, f.door = door;
        P.fronts.push_back(f);
    };
    if (airlock_volume >= 0) {
        const Vol& a = P.volumes[static_cast<std::size_t>(airlock_volume)];
        add_front(airlock_volume, a.x0, a.x1, P.door, true);
        for (const auto& sp : spans_of(m.x0, m.x1, {{a.x0 - 0.0625, a.x1 + 0.0625}})) add_front(0, sp.first, sp.second, P.door, false);
    } else {
        add_front(0, m.x0, m.x1, P.door, true);
    }
    for (std::size_t k = 1; k < P.volumes.size(); ++k)
        if (P.volumes[k].role == Plan::wing) add_front(static_cast<int>(k), P.volumes[k].x0, P.volumes[k].x1, down8((P.volumes[k].x0 + P.volumes[k].x1) / 2), false);
    P.symmetric = !wing && !mast;
    for (std::size_t a = 0; a < P.fronts.size(); ++a)
        for (std::size_t b = 0; b < P.fronts.size(); ++b)
            if (P.fronts[a].volume == 0 && P.fronts[b].volume == 0 && std::fabs(P.fronts[a].x0 + P.fronts[b].x1 - 2 * P.door) < 1e-9 &&
                std::fabs(P.fronts[a].x1 + P.fronts[b].x0 - 2 * P.door) < 1e-9)
                P.fronts[a].mirror = static_cast<int>(b);
    return Fit::ok;
}

const int kCandidates[4] = {kWing, kAirlock, kDome, kMast};

bool plan_of(const Building& b, Plan& P) {
    FeatureRng rng(b.seed, salt("module_plan"));
    Spec s;
    s.architecture = b.architecture;
    s.w = b.w, s.h = b.h;
    s.storeys = b.storeys == 1 ? 2 : 1;
    s.shape = std::clamp(b.shape, 0, 1);
    s.wall = std::clamp(b.wall, 0, 1);
    double f[10];
    for (double& v : f) v = rng.uniform();
    const int wing_side = rng.below(2), mast_side = rng.below(2);
    const double r_count = rng.uniform();
    const uint64_t order = rng.next();
    const int want = r_count < 0.15 ? 0 : (r_count < 0.55 ? 1 : (r_count < 0.9 ? 2 : 3));
    std::vector<int> c(kCandidates, kCandidates + 4);
    for (std::size_t k = c.size(); k > 1; --k) std::swap(c[k - 1], c[static_cast<std::size_t>(hash3(order, static_cast<int64_t>(k), 1) % k)]);
    for (int n = want; n >= 0; --n) {
        std::vector<std::vector<int>> sets;
        for (int mask = 0; mask < 16; ++mask) {
            if (std::popcount(static_cast<unsigned>(mask)) != n) continue;
            std::vector<int> parts;
            for (int k = 0; k < 4; ++k)
                if (mask & (1 << k)) parts.push_back(c[static_cast<std::size_t>(k)]);
            sets.push_back(parts);
        }
        std::stable_sort(sets.begin(), sets.end(), [&](const std::vector<int>& a, const std::vector<int>& bb) {
            int ra = 0, rb = 0;
            for (const int q : a) ra += static_cast<int>(std::find(c.begin(), c.end(), q) - c.begin());
            for (const int q : bb) rb += static_cast<int>(std::find(c.begin(), c.end(), q) - c.begin());
            return ra < rb;
        });
        for (const std::vector<int>& parts : sets)
            for (int flip = 0; flip < 2; ++flip) {
                s.parts = parts;
                s.wing_side = wing_side ^ flip, s.mast_side = mast_side ^ flip;
                for (const double share : {1.0, 0.5, 0.0}) {
                    for (int k = 0; k < 10; ++k) s.f[k] = k < 4 ? f[k] * share : f[k];
                    for (int squeeze = 0; squeeze < 24; ++squeeze) {
                        const Fit fit = lay_out(s, squeeze * 0.125, P);
                        if (fit == Fit::ok) return true;
                        if (fit == Fit::no) break;
                    }
                }
            }
    }
    return false;
}

}  // namespace

const char* module_part_name(int part) {
    switch (part) {
        case kWing: return "wing";
        case kAirlock: return "airlock";
        case kDome: return "dome";
        case kMast: return "mast";
        default: return "?";
    }
}

ModulePlan plan_module(const Building& b) {
    Plan P;
    const Nums K(b.architecture);
    if (!plan_of(b, P)) {
        Building least = b;
        least.storeys = 0;
        if (!plan_of(least, P)) {
            // nothing fits (a rectangle the kind refuses): the main module as small as it comes
            P = Plan{};
            P.w = b.w, P.h = b.h;
            P.architecture = b.architecture;
            Vol m;
            m.x0 = 0.0625, m.x1 = std::max(1.0, b.w - 0.0625), m.y1 = b.h, m.y0 = b.h - kModuleLeast, m.zw = K.one;
            P.volumes.push_back(m);
            P.door = (m.x0 + m.x1) / 2;
            Plan::Front f;
            f.volume = 0, f.x0 = m.x0, f.x1 = m.x1, f.axis = P.door, f.door = true;
            P.fronts.push_back(f);
        }
    }
    // ---- the places of each front for windows, which have them, or a band
    FeatureRng looks(b.seed, salt("module_fronts"));
    for (std::size_t k = 0; k < P.fronts.size(); ++k) {
        Plan::Front& fr = P.fronts[k];
        const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
        const int rule = looks.chance(0.5) ? 90 : 150;
        const int steps = 1 + looks.below(3);
        const uint64_t bits = looks.next();
        const bool band = looks.chance(0.3);
        if (fr.mirror >= 0 && fr.mirror < static_cast<int>(k)) {
            const Plan::Front& o = P.fronts[static_cast<std::size_t>(fr.mirror)];
            fr.band = o.band;
            for (auto it = o.slot.rbegin(); it != o.slot.rend(); ++it) fr.slot.push_back(2 * P.door - *it);
            fr.window.assign(o.window.rbegin(), o.window.rend());
            continue;
        }
        if (v.role == Plan::airlock) continue;
        // places a metre apart about the door (the door's place in the middle) or about the middle of the front
        const bool about_door = v.role == Plan::main;
        if (about_door) {
            for (int i = 1; i < 16; ++i)
                for (const double x : {P.door - i, P.door + i})
                    if (x - 0.5 >= fr.x0 + 0.125 - 1e-9 && x + 0.5 <= fr.x1 - 0.125 + 1e-9) fr.slot.push_back(x);
            std::sort(fr.slot.begin(), fr.slot.end());
        } else {
            const double room = std::min(fr.axis - fr.x0, fr.x1 - fr.axis) - 0.125;
            const int odd = 2 * static_cast<int>(std::floor(room - 0.5 + 1e-9)) + 1, even = 2 * static_cast<int>(std::floor(room + 1e-9));
            const int n = std::max(0, std::max(odd, even));
            for (int i = 0; i < n; ++i) fr.slot.push_back(fr.axis + (i - (n - 1) / 2.0));
        }
        const int n = static_cast<int>(fr.slot.size());
        fr.window.assign(static_cast<std::size_t>(n), 0);
        if (n == 0) continue;
        // the rhythm: a row of rule 90 or 150 about the door (over the places of both sides) or the middle
        int half = n;
        if (about_door) {
            int left = 0;
            for (const double x : fr.slot) left += x < P.door;
            half = std::max(left, n - left);
        }
        // (a row that has died out is taken as it started; a main front whose row started empty has a window at every place,
        // so that a front with room for windows has some, a wing's now and then none)
        std::vector<uint8_t> row = about_door ? symmetric_row(2 * half, rule, steps, bits) : symmetric_row(n, rule, steps, bits);
        if (std::find(row.begin(), row.end(), 1) == row.end()) row = about_door ? symmetric_row(2 * half, rule, 0, bits) : symmetric_row(n, rule, 0, bits);
        if (about_door && std::find(row.begin(), row.end(), 1) == row.end()) std::fill(row.begin(), row.end(), 1);
        for (int i = 0; i < n; ++i) {
            int at = i;
            if (about_door) {
                const double x = fr.slot[static_cast<std::size_t>(i)];
                const int out = static_cast<int>(std::lround(std::fabs(x - P.door))) - 1;
                at = x < P.door ? half - 1 - out : half + out;
            }
            fr.window[static_cast<std::size_t>(i)] = row[static_cast<std::size_t>(std::clamp(at, 0, static_cast<int>(row.size()) - 1))];
        }
        // a band: on a wing's front (one from end to end), or on a main front of two storeys with no airlock before it, above
        // the door (never one broken by the door into two)
        const bool airlock = has(P.parts, kAirlock);
        fr.band = band && n >= 2 && (v.role == Plan::wing || (v.role == Plan::main && v.zw >= K.two - 1e-9 && !airlock));
        if (fr.band) std::fill(fr.window.begin(), fr.window.end(), 0);
    }
    // ---- a main front of two storeys with no airlock before it that has no windows has a band above its door
    if (!has(P.parts, kAirlock))
        for (Plan::Front& fr : P.fronts) {
            const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
            if (v.role != Plan::main || fr.band || v.zw < K.two - 1e-9 || fr.slot.size() < 2) continue;
            if (std::find(fr.window.begin(), fr.window.end(), 1) == fr.window.end()) fr.band = true;
        }
    // ---- at dusk the windows are lit (by day their glass is dark): in no row of windows (one front, or fronts whose
    // windows stand at one height) are two lit alone that are mirror images about the door or about the middle of their
    // front, as a pair of eyes would be; there the one to the east is put out. (Every window is lit, so there is no pair
    // further out to light; a band is one window, lit.)
    for (Plan::Front& fr : P.fronts) fr.lit = fr.window;
    {
        struct Win {
            int front;
            std::size_t i;
            double x, axis;
        };
        std::vector<std::vector<Win>> rows;
        std::vector<long> keys;
        std::vector<int> bands;  // the bands in each row
        for (std::size_t k = 0; k < P.fronts.size(); ++k) {
            const Plan::Front& fr = P.fronts[k];
            const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
            const long key = std::lround(v.y1 * 64);
            std::size_t r = 0;
            while (r < keys.size() && keys[r] != key) ++r;
            if (r == keys.size()) keys.push_back(key), rows.emplace_back(), bands.push_back(0);
            if (fr.band && !fr.door) ++bands[r];  // (a band above a door stands higher than the windows)
            for (std::size_t i = 0; i < fr.slot.size(); ++i)
                if (fr.window[i]) rows[r].push_back({static_cast<int>(k), i, fr.slot[i], fr.axis});
        }
        for (std::size_t r = 0; r < rows.size(); ++r) {
            const std::vector<Win>& row = rows[r];
            if (row.size() != 2 || bands[r] > 0) continue;
            const double sum = row[0].x + row[1].x;
            const bool pair = std::fabs(sum - 2 * P.door) < 1e-9 || (row[0].front == row[1].front && std::fabs(sum - 2 * row[0].axis) < 1e-9);
            if (!pair) continue;
            const Win& e = row[0].x > row[1].x ? row[0] : row[1];
            P.fronts[static_cast<std::size_t>(e.front)].lit[e.i] = 0;
        }
    }
    return P;
}

namespace {

// ============================================================ drawing ==

struct World {
    const Scale& S;
    const Building& b;
    const Plan& P;
    Projection V;
    int weather = 0, frame = 0;
    bool dusk = false, snowy = false;
    TorusLayout L;
    Grid grime;
    uint8_t light = kCyan, skin = kHull;
    World(const Scale& s, const Building& bb, const Plan& p, const Tint& tint, int w, int f)
        : S(s), b(bb), P(p), V(standing_view(p.h * s.T)), weather(w), frame(f), L(patches_of(bb)) {
        const Biome& biome = biome_of(tint);
        dusk = biome.lamps;
        snowy = biome.snow;
        grime = L.blobs(1, life_rule("B4678/S35678"), 0.44, 30);
        light = static_cast<uint8_t>(kCyan + std::clamp(bb.paint, 0, 3));
        skin = bb.wall == 1 ? kHullDark : kHull;
    }
    bool at(const Grid& g, int x, int y) const { return patch_at(S, g, x, y) != 0; }
    double T() const { return S.T; }
    int row(double y, double z) const { return static_cast<int>(std::lround(V.row(V3{0, y * S.T, z * S.T}))); }
    int rows(double m) const { return static_cast<int>(std::lround(V.rows_up(m * S.T))); }
};

// A pixel of plating on a wall: panels a metre square, their seams dark with a lit edge below them; a skirt at the foot;
// grime low down with the years. (u, v): columns east of the wall's west end, rows up from its foot.
void plating_px(const World& w, Flat& p, int x, int y, int u, int v) {
    const Scale& S = w.S;
    const int T = S.T, lu = floor_mod(u, T), lv = floor_mod(v, T), skirt = S.px(6);
    int tone = 4;
    if (lu == 0) tone = 2;
    else if (lu == 1) tone = 5;
    if (lv == T - 1) tone = 2;
    else if (lv == T - 2) tone = 5;
    if (!S.small() && (lu == 3 || lu == T - 3) && (lv == 3 || lv == T - 4)) tone = 6;  // the bolts at the corners of a panel
    if (v < skirt) tone = v == skirt - 1 ? 5 : 3;
    if (w.weather > 0 && w.at(w.grime, x, y) && v < S.px(24)) tone -= 1;
    p.put(x, y, w.skin, tone - 1);
}

int reveal_top(const Scale& S) { return S.pick(1, 2, 2); }
int reveal_west(const Scale& S) { return S.pick(1, 1, 2); }

// A window set into the plating: its reveal along the top and down the west side, a frame, and glass: lit at dusk in the
// light of the module's paint, else dark, the sky in its upper west corner and a glint across it.
void module_window(const World& w, Flat& p, int x0, int x1, int top, int bottom, bool lit) {
    const Scale& S = w.S;
    const int rt = reveal_top(S), rw = reveal_west(S), fr = S.pick(1, 1, 2);
    for (int y = top; y < bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            if (y < top + rt || x < x0 + rw) {
                p.put(x, y, kHullDark, y < top + rt ? 1 : 2);
                continue;
            }
            if (x < x0 + rw + fr || x >= x1 - fr || y < top + rt + fr || y >= bottom - fr) {
                p.put(x, y, kHullDark, y < top + rt + fr ? 5 : 3);
                continue;
            }
            const int gy = y - (top + rt + fr);
            if (w.dusk && lit) {
                p.put(x, y, w.light, gy < S.px(2) ? 4 : ((x - x0 + gy) % 9 == 0 ? 7 : 5));
                continue;
            }
            int tone = (x - x0 + gy) % 9 == 0 ? 5 : (gy < S.px(2) ? 3 : 2);
            if (2 * x < x0 + x1 && 2 * y < top + bottom) tone += 1;
            p.put(x, y, kGlass, tone);
        }
}

// The sliding door: two leaves that meet in the middle, set back in a frame that is lit, over a sill of hazard stripes.
void module_door(const World& w, Flat& p, int cx, int half, int top, int bottom) {
    const Scale& S = w.S;
    const int fr = S.px(3), stripe = S.pick(4, 4, 6), rt = reveal_top(S), rw = reveal_west(S);
    for (int y = top - fr; y < bottom; ++y)
        for (int x = cx - half - fr; x < cx + half + fr; ++x) {
            if (y < top || x < cx - half || x >= cx + half) {
                p.put(x, y, w.light, (y < top - 1 || x < cx - half - 1 || x >= cx + half + 1) ? 6 : 8);
                continue;
            }
            const int u = x - (cx - half), v = y - top;
            if (v < rt || u < rw) {
                p.put(x, y, kHullDark, v < rt ? 0 : 1);  // the reveal: the door slides set back
                continue;
            }
            if (y >= bottom - S.px(4)) {
                const bool hazard = floor_mod(x + y, stripe) < stripe / 2;
                p.put(x, y, hazard ? kHazard : kHullDark, hazard ? 6 : 2);
                continue;
            }
            int tone = 5;
            if (x == cx - 1) tone = 2;
            else if (x == cx) tone = 6;
            if (u == rw) tone = 6;
            if (u == 2 * half - 1) tone = 3;
            if (v == S.px(18) || v == S.px(34)) tone = 3;
            if (v < rt + S.px(3)) tone -= 2;
            p.put(x, y, kHullDark, tone);
        }
}

// Draws the south face of a volume flat: its plating, its windows (or band), its door.
Flat draw_front(const World& w, int volume) {
    const Scale& S = w.S;
    const Plan& P = w.P;
    const Vol& v = P.volumes[static_cast<std::size_t>(volume)];
    const double T = w.T();
    const int x0 = static_cast<int>(std::lround(v.x0 * T)), x1 = static_cast<int>(std::lround(v.x1 * T)), H = w.row(v.y1, 0), top = H - w.rows(v.zw);
    Flat p(x0 - S.px(6), top - 2, x1 - x0 + 2 * S.px(6), H - top + 2 + S.px(4));
    for (int y = top; y < H; ++y)
        for (int x = x0; x < x1; ++x) plating_px(w, p, x, y, x - x0, H - 1 - y);
    const Nums K(P.architecture);
    const int wtop = H - w.rows(kWinHead), wbottom = H - w.rows(kWinSill), half = static_cast<int>(std::lround(kWinHalf * T));
    for (const Plan::Front& fr : P.fronts) {
        if (fr.volume != volume) continue;
        if (fr.door) {
            const int cx = static_cast<int>(std::lround(P.door * T)), dh = static_cast<int>(std::lround(P.door_w * T / 2));
            module_door(w, p, cx, dh, H - w.rows(P.door_h), H);
        }
        if (fr.band) {
            // one band of glass from end to end of the front (on a main front, above its door)
            const int a = static_cast<int>(std::lround(fr.x0 * T)) + S.px(8), b = static_cast<int>(std::lround(fr.x1 * T)) - S.px(8);
            if (fr.door) module_window(w, p, a, b, H - w.rows(K.band_head), H - w.rows(K.band_sill), true);
            else module_window(w, p, a, b, wtop, wbottom, true);
            continue;
        }
        for (std::size_t i = 0; i < fr.slot.size(); ++i) {
            if (!fr.window[i]) continue;
            const int cx = static_cast<int>(std::lround(fr.slot[i] * T));
            module_window(w, p, cx - half, cx + half, wtop, wbottom, fr.lit[i] != 0);
        }
    }
    return p;
}

void draw_module(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade) {
    const Plan P = plan_module(s);
    const World w(S, s, P, tint, weather, frame);
    const double T = S.T;
    Solids so(p, w.V);
    enum class Part : uint8_t { wall, rim, kit, dress };
    std::vector<Part> of;
    const auto tag = [&](Part part) {
        while (static_cast<int>(of.size()) < so.count()) of.push_back(part);
    };
    const auto snow_on = [&w](const Surf& f) { return w.snowy && f.n.z > 0.5; };
    // a point of plating on a roof (or a top): panels a metre square, their seams laid along it, grime in patches
    const auto roof_plate = [&](const Surf& f, int extra) -> Paint {
        if (snow_on(f)) return Paint{kSnow, (cell(f.u) + cell(f.v)) % 11 == 0 ? 6 : 7};
        const int lu = floor_mod(cell(f.u), S.T), lv = floor_mod(cell(w.V.rows_back(f.v)), std::max(2, static_cast<int>(w.V.rows_back(S.T))));
        int tone = 6 + extra;
        if (lu == 0 || lv == 0) tone = 4 + extra;
        else if (lu == 1 || lv == 1) tone = 7 + extra;
        if (w.weather > 0 && w.at(w.grime, f.sx, f.sy) && (w.weather >= 2 || (f.sx + f.sy) % 3 == 0)) tone -= 1;
        return Paint{w.skin, tone};
    };
    std::vector<Flat> fronts(P.volumes.size());
    for (std::size_t k = 0; k < P.volumes.size(); ++k) fronts[k] = draw_front(w, static_cast<int>(k));
    // ---- the volumes: boxes of plating, their fronts drawn flat, their roofs plates; a rim round each roof
    for (std::size_t k = 0; k < P.volumes.size(); ++k) {
        const Vol& v = P.volumes[k];
        const Flat& front = fronts[k];
        const double x0 = v.x0 * T, x1 = v.x1 * T, y0 = v.y0 * T, y1 = v.y1 * T, z = v.zw * T;
        so.box(V3{x0, y0, 0}, V3{x1, y1, z}, [&](const Surf& f) -> Paint {
            if (f.face == Face::south) {
                const Ink i = front.get(f.sx, f.sy);
                if (i.ramp != kAir) return Paint{i.ramp, i.tone};
                return Paint{w.skin, 3};
            }
            return roof_plate(f, -1);
        });
        tag(Part::wall);
        const double rw = kRimW * T, rh = kRim * T;
        const auto rim = [&](const Surf& f) -> Paint {
            if (f.face == Face::top) return snow_on(f) ? Paint{kSnow, 7} : Paint{w.skin, 7};
            return Paint{w.skin, f.v > rh - 1.0 ? 6 : 4};
        };
        so.box(V3{x0, y1 - rw, z}, V3{x1, y1, z + rh}, rim);
        so.box(V3{x0, y0, z}, V3{x1, y0 + rw, z + rh}, rim);
        so.box(V3{x0, y0, z}, V3{x0 + rw, y1, z + rh}, rim);
        so.box(V3{x1 - rw, y0, z}, V3{x1, y1, z + rh}, rim);
        tag(Part::rim);
    }
    // ---- what stands out of the fronts: pillars at the corners of each front, the band of lights under the rim of the
    // main front, whose light runs along it (one in four lit, a light a frame)
    {
        const double out = S.pick(1.0, 1.5, 2.0), pw = kPillar * T;
        for (const Plan::Front& fr : P.fronts) {
            const Vol& v = P.volumes[static_cast<std::size_t>(fr.volume)];
            const double y1 = v.y1 * T, z = v.zw * T;
            for (const double x : {fr.x0 * T, fr.x1 * T - pw}) {
                if (std::fabs(x - v.x0 * T) > 0.5 && std::fabs(x + pw - v.x1 * T) > 0.5) continue;  // (only at the corners of its volume)
                so.box(V3{x, y1, 0}, V3{x + pw, y1 + out, z}, [&, x](const Surf& f) -> Paint {
                    if (f.face == Face::top) return snow_on(f) ? Paint{kSnow, 7} : Paint{kHullDark, 6};
                    const int u = cell(f.p.x - x);
                    return Paint{kHullDark, u == 0 ? 6 : (f.p.x > x + pw - 1.5 ? 2 : 4)};
                });
            }
        }
        const Vol& m = P.volumes[0];
        const double bz1 = (m.zw - kBandDown) * T, bz0 = bz1 - kBandH * T, pitch = S.px(4);
        for (const Plan::Front& fr : P.fronts) {
            if (fr.volume != 0) continue;
            const double a = fr.x0 * T + kPillar * T, b = fr.x1 * T - kPillar * T, from = m.x0 * T;
            so.box(V3{a, m.y1 * T, bz0}, V3{b, m.y1 * T + S.d(1.5), bz1}, [&, from, pitch](const Surf& f) -> Paint {
                if (f.face == Face::top) return Paint{kHullDark, 5};
                const int k = cell((f.p.x - from) / pitch), lu = floor_mod(cell(f.p.x - from), static_cast<int>(pitch));
                if (lu == static_cast<int>(pitch) - 1) return Paint{kHullDark, 2};
                const bool on = floor_mod(k - w.frame, kSmokeFrames) < 2;
                return Paint{w.light, on ? (f.v > bz1 - bz0 - 1.0 ? 8 : 7) : 3};
            });
        }
        tag(Part::dress);
    }
    // ---- what stands on the roofs
    for (const Plan::Kit& k : P.kit) {
        const Vol& v = P.volumes[static_cast<std::size_t>(k.volume)];
        const double z = v.zw * T, x0 = k.x0 * T, x1 = k.x1 * T, y0 = k.y0 * T, y1 = k.y1 * T, h = k.h * T;
        switch (k.what) {
            case Plan::Kit::vent: {
                const int slat = S.px(3);
                so.box(V3{x0, y0, z}, V3{x1, y1, z + h}, [&, x0](const Surf& f) -> Paint {
                    if (f.face == Face::top) return snow_on(f) ? Paint{kSnow, 7} : Paint{kHullDark, cell(w.V.rows_back(f.v)) % 2 == 0 ? 6 : 3};  // its grille
                    const int vv = cell(f.v);
                    if (f.p.x < x0 + 1.0) return Paint{kHullDark, 6};
                    return Paint{kHullDark, vv % slat == slat / 2 ? 2 : 5};
                });
                break;
            }
            case Plan::Kit::hatch: {
                const int stripe = S.pick(4, 4, 6);
                so.box(V3{x0, y0, z}, V3{x1, y1, z + std::max(1.0, h)}, [&](const Surf& f) -> Paint {
                    if (f.face != Face::top) return Paint{kHazard, 3};
                    if (snow_on(f)) return Paint{kSnow, 7};
                    const int u = cell(f.u), vv = cell(w.V.rows_back(f.v));
                    if (u == 0 || vv == 0) return Paint{kHazard, 7};
                    return Paint{kHazard, floor_mod(u + vv, stripe) < stripe / 2 ? 5 : 2};
                });
                break;
            }
            case Plan::Kit::cells: {
                // a panel tilted to the south on its frame: rows of dark cells in silver frames, a glint in the corner of each
                const int cw = S.px(12), ch = S.px(10), glint = S.px(3);
                so.wedge(V3{x0, y0, z}, V3{x1, y1, z + S.d(2)}, z + h, [&, x0](const Surf& f) -> Paint {
                    if (f.face != Face::top) return Paint{kHull, f.v < 1.0 ? 3 : 5};
                    if (w.snowy) return Paint{kSnow, 7};
                    const int cu = floor_mod(cell(f.p.x - x0), cw), cv = floor_mod(cell(w.V.rows_back(f.v) * 1.6), ch);
                    if (cu == cw - 1 || cv == ch - 1) return Paint{kHull, cu == cw - 1 && cv == ch - 1 ? 7 : 6};
                    return Paint{kSolar, cu + cv < glint ? 6 : (cu > cw - 1 - glint && cv > ch - 1 - glint ? 3 : 4)};
                });
                break;
            }
            case Plan::Kit::dome: {
                // a dome of glass in ribs of plating, on a ring: on the axis, alone
                const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, r = (x1 - x0) / 2, ring = S.d(3);
                so.cylinder(V3{cx, cy, z}, r, ring, [&](const Surf& f) -> Paint {
                    if (f.face == Face::top) return Paint{w.skin, 6};
                    return Paint{w.skin, f.band - (f.v < 1.0 ? 1 : 0)};
                });
                so.dome(V3{cx, cy, z + ring}, r, h, [&](const Surf& f) -> Paint {
                    if (snow_on(f) && f.n.z > 0.8) return Paint{kSnow, 7};
                    const double turns = f.u / (2 * 3.14159265358979 * std::max(1.0, std::sqrt((f.p.x - cx) * (f.p.x - cx) + (f.p.y - cy) * (f.p.y - cy))));
                    const bool rib = std::fabs(f.p.x - cx) < 0.75 || floor_mod(cell(turns * 12 * 64), 64) < 7;
                    if (rib) return Paint{w.skin, f.band};
                    if (w.dusk) return Paint{w.light, f.band >= 6 ? 7 : 6};
                    return Paint{kSky, f.band + (f.n.x < -0.3 ? 1 : 0)};
                });
                break;
            }
            case Plan::Kit::mast: {
                // a mast of a tube with two cross-arms, a beacon on its top that blinks in the loop
                const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, r = S.pick(0.6, 0.8, 1.0), top = z + h;
                const auto iron = [&](const Surf& f) -> Paint { return Paint{kIron, f.band >= 6 ? 6 : (f.band >= 4 ? 4 : 3)}; };
                so.cylinder(V3{cx, cy, z}, r, h, iron);
                for (const double at : {0.55, 0.8}) so.rod(V3{cx - S.d(4), cy, z + h * at}, V3{cx + S.d(4), cy, z + h * at}, S.pick(0.5, 0.6, 0.75), iron);
                const bool on = frame % 4 < 2;
                so.box(V3{cx - S.d(1.5), cy - S.d(1.5), top}, V3{cx + S.d(1.5), cy + S.d(1.5), top + S.d(2.5)},
                       [on](const Surf& f) -> Paint { return Paint{kCrimson, on ? (f.face == Face::top ? 8 : 7) : 3}; });
                break;
            }
        }
    }
    tag(Part::kit);
    // ---- light and shadow; what glows in the inks of light is lit from within: no shade falls on it, no outline darkens it
    const Canvas before = p.c;
    const int n = so.count();
    so.shade(0, n, [&](int shape, int) { return of[static_cast<std::size_t>(shape)] != Part::dress; });
    if (front_shade) so.shade_front(0, n, [&](int shape, int face) {
        const Part q = of[static_cast<std::size_t>(shape)];
        return q == Part::dress || (face == static_cast<int>(Face::south) && q == Part::wall);
    });
    so.outline(0, n);
    for (std::size_t i = 0; i < p.c.px.size(); ++i) {
        const uint8_t r = before.px[i].ramp;
        if ((r == kCyan || r == kAmber || r == kLime || r == kCrimson) && p.c.px[i].ramp == r) p.c.px[i] = before.px[i];
    }
    so.shadow(0, n, kThingShade, kThingShade2);
}

void draw_module_part(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part != 1) draw_module(S, p, s, tint, weather, frame, true);
}

// ============================================================ the kind ==

// Does a module with these choices fit its rectangle, with no additions? (Counted in tiles: the same at every size and
// for every seed.)
bool module_fits(const Building& b) {
    static std::mutex lock;
    static std::map<std::pair<int, int>, bool> known;  // (by the architecture, and the rectangle with the choices)
    const int storeys = b.storeys == 1 ? 2 : 1;
    const std::pair<int, int> key{b.architecture, (b.w * 64 + b.h) * 3 + storeys};
    {
        const std::lock_guard<std::mutex> hold(lock);
        const auto it = known.find(key);
        if (it != known.end()) return it->second;
    }
    Spec sp;
    sp.architecture = b.architecture;
    sp.w = b.w, sp.h = b.h, sp.storeys = storeys;
    bool ok = false;
    Plan P;
    for (int squeeze = 0; squeeze < 24; ++squeeze) {
        const Fit fit = lay_out(sp, squeeze * 0.125, P);
        if (fit == Fit::ok) ok = true;
        if (fit != Fit::shadow) break;
    }
    const std::lock_guard<std::mutex> hold(lock);
    known[key] = ok;
    return ok;
}

void settle_module(Building& s, FeatureRng& rng) {
    const bool tall = rng.chance(0.35);
    const int wall = rng.chance(0.6) ? 0 : 1;
    const int shape = rng.chance(0.4) ? 1 : 0;
    const int paint = rng.below(4);
    if (s.storeys < 0) {
        s.storeys = tall ? 1 : 0;
        Building t = s;
        if (s.storeys == 1 && !module_fits(t)) s.storeys = 0;
    }
    if (s.wall < 0) s.wall = wall;
    if (s.shape < 0) s.shape = shape;
    if (s.paint < 0) s.paint = paint;
}

// (Counted in tiles: the same at every size.)
std::string refuse_module(const Scale&, const Building& b) {
    Building t = b;
    if (t.storeys < 0) t.storeys = 0;
    if (module_fits(t)) return "";
    const BuildingKind& kind = module_kind().info;
    for (int h = b.h + 1; h <= kind.max_h; ++h) {
        Building u = t;
        u.h = h;
        if (module_fits(u))
            return "a module " + std::to_string(b.h) + " tiles high" + (b.storeys == 1 ? " of two storeys" : "") + " leaves its roof too little room: it needs " +
                   std::to_string(h) + " tiles of height at least";
    }
    return "a module " + std::to_string(b.w) + " x " + std::to_string(b.h) + " has no room for its roof in any rectangle a module may have";
}

std::vector<BuildingOpening> module_openings(const Scale& S, const Building& s) {
    const Plan P = plan_module(s);
    const Nums K(P.architecture);
    const double T = S.T;
    const Projection V = standing_view(P.h * T);
    const auto foot_of = [&](const Vol& v) { return static_cast<int>(std::lround(V.row(V3{0, v.y1 * T, 0}))); };
    const auto rows = [&](double m) { return static_cast<int>(std::lround(V.rows_up(m * T))); };
    std::vector<BuildingOpening> out;
    for (const Plan::Front& fr : P.fronts)
        if (fr.door) {
            const int foot = foot_of(P.volumes[static_cast<std::size_t>(fr.volume)]), cx = static_cast<int>(std::lround(P.door * T)), half = static_cast<int>(std::lround(P.door_w * T / 2));
            out.push_back({true, cx - half, foot - rows(P.door_h), cx + half, foot});
        }
    const int half = static_cast<int>(std::lround(kWinHalf * T));
    for (const Plan::Front& fr : P.fronts) {
        const int foot = foot_of(P.volumes[static_cast<std::size_t>(fr.volume)]), top = foot - rows(kWinHead), bottom = foot - rows(kWinSill);
        if (fr.band) {
            // a band: one window from end to end (on a main front, above its door)
            const int a = static_cast<int>(std::lround(fr.x0 * T)) + S.px(8), b = static_cast<int>(std::lround(fr.x1 * T)) - S.px(8);
            if (fr.door) out.push_back({false, a, foot - rows(K.band_head), b, foot - rows(K.band_sill)});
            else out.push_back({false, a, top, b, bottom});
            continue;
        }
        for (std::size_t i = 0; i < fr.slot.size(); ++i)
            if (fr.window[i]) {
                const int cx = static_cast<int>(std::lround(fr.slot[i] * T));
                out.push_back({false, cx - half, top, cx + half, bottom});
            }
    }
    return out;
}

std::vector<Box> whole(const Scale&, const Building& b) { return {{0, 0, b.w, b.h}}; }
bool module_moves(const Building&) { return true; }

}  // namespace

void draw_module_checked(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade) {
    draw_module(S, p, s, tint, weather, frame, front_shade);
}

const Kind& module_kind() {
    static const Kind kind = {
        {"module", 3, 4, 12, 10, "a module of a station: a main module and a lower wing, an airlock, a dome or a mast; plating, a sliding door, lights that run along "
                                 "a band, a roof with vents or solar cells"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"plating", "housing"}},
            {"shape", {"vents", "solar"}},
            {"paint", {"cyan", "amber", "green", "red"}},
        },
        settle_module,
        refuse_module,
        draw_module_part,
        false,
        module_openings,
        whole,
        module_moves,
    };
    return kind;
}

}  // namespace spritegen::tiles::building_detail
