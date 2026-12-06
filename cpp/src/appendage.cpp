// Rigged appendages (legs, antennae, horns, tentacles): placement on the body,
// per-frame rasterization with cylinder shading, two-bone IK.
#include <algorithm>
#include <cmath>

#include "spritegen/anatomy.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/image.hpp"
#include "spritegen/model.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/raster_util.hpp"
#include "spritegen/rng.hpp"

namespace spritegen {

namespace {

constexpr double kTurnDeg = 1.0 / 360.0;

struct Pt {
    double u, y;
};

Pt dir(double turns) { return Pt{detmath::cos_turns(turns), detmath::sin_turns(turns)}; }

uint32_t ramp_pick(const std::vector<uint32_t>& r, double s) {
    if (r.empty()) return 0xFF404040u;
    const int i = std::clamp(static_cast<int>(std::floor(s * (r.size() - 1) + 0.5)), 0, static_cast<int>(r.size()) - 1);
    return r[i];
}

// The original generator's colouring (SpriteGenerator::shade) for the cells
// of one appendage: the noise tone of the cell, the chain's own silhouette
// edges lit and shaded, a highlight where the palette changes a lot. The
// side edges come last (the same step), so mirrored chains match.
void classic_chain_colors(const SpriteModel& m, bool tip_accent, const std::vector<float>& along,
                          std::vector<ChainCell>& cells) {
    const ClassicInfo& ci = m.classic;
    if (ci.scheme.empty() || ci.field1.empty() || ci.col_x.empty() || cells.empty()) return;
    const int W = m.width, H = m.height;
    int x0 = cells[0].x, x1 = x0, y0 = cells[0].y, y1 = y0;
    for (const ChainCell& c : cells) {
        x0 = std::min<int>(x0, c.x);
        x1 = std::max<int>(x1, c.x);
        y0 = std::min<int>(y0, c.y);
        y1 = std::max<int>(y1, c.y);
    }
    const int gw = x1 - x0 + 1, gh = y1 - y0 + 1;
    std::vector<uint8_t> occ(static_cast<std::size_t>(gw) * gh, 0);
    for (const ChainCell& c : cells) occ[static_cast<std::size_t>(c.y - y0) * gw + (c.x - x0)] = 1;
    const auto has = [&](int x, int y) {
        return x >= x0 && y >= y0 && x <= x1 && y <= y1 && occ[static_cast<std::size_t>(y - y0) * gw + (x - x0)];
    };
    const int N = static_cast<int>(ci.scheme.size());
    // the noise at a mirrored column (field1 has a one-sample border)
    const auto f1 = [&](int cx, int y) {
        return static_cast<double>(ci.field1_at(std::clamp(cx, -1, ci.max_col + 1), std::clamp(y, -1, H)));
    };
    // GDScript arrays accept negative indices (counted from the end)
    const auto pick = [&](double v) -> const Color& {
        int i = static_cast<int>(std::floor(v * (N - 1)));
        if (i < 0) i += N;
        return ci.scheme[std::clamp(i, 0, N - 1)];
    };
    const auto dist = [](const Color& p, const Color& q) {
        return (std::fabs(static_cast<double>(p.r) - q.r) + std::fabs(static_cast<double>(p.g) - q.g)) +
               std::fabs(static_cast<double>(p.b) - q.b);
    };
    for (std::size_t i = 0; i < cells.size(); ++i) {
        ChainCell& c = cells[i];
        const int cx = ci.col_x[std::clamp<int>(c.x, 0, W - 1)], cy = std::clamp<int>(c.y, 0, H - 1);
        const double v0 = f1(cx, cy);
        const Color& p0 = pick(v0);
        const bool contrast = dist(p0, pick(f1(cx, cy - 1))) + dist(p0, pick(f1(cx, cy + 1))) +
                                  dist(p0, pick(f1(cx - 1, cy))) + dist(p0, pick(f1(cx + 1, cy))) >
                              2.0;
        double n = detmath::pow(std::fabs(v0), 1.5) * 3.0;
        n = has(c.x, c.y + 1) ? n : (n - 0.45) * 0.8;
        n = has(c.x, c.y - 1) ? n : (n + 0.45) * 1.2;
        n = has(c.x + 1, c.y) ? n : (n + 0.2) * 1.1;
        n = has(c.x - 1, c.y) ? n : (n + 0.2) * 1.1;
        n = contrast ? (n + 0.3) * 1.5 : n;
        const bool tip = tip_accent && along[i] > 0.8 && !ci.eye_scheme.empty();
        if (!tip) n *= 0.85;  // a little darker: it is behind the body
        const std::vector<Color>& pal = tip ? ci.eye_scheme : ci.scheme;
        const int M = static_cast<int>(pal.size());
        c.rgba = pack_rgba8(pal[std::clamp(static_cast<int>(std::floor(std::clamp(n, 0.0, 1.0) * (M - 1))), 0, M - 1)]);
    }
}

}  // namespace

// --- inverse kinematics ------------------------------------------------------

// Angles (turns) of a two-segment limb from `hip` reaching for `foot`; the knee
// bends toward `bend` (-1 / +1 in u).
void solve_two_bone(double hu, double hy, double fu, double fy, double l1, double l2, double bend, double& a1,
                    double& a2) {
    const double du = fu - hu, dy = fy - hy;
    double d = std::sqrt(du * du + dy * dy);
    d = std::clamp(d, std::fabs(l1 - l2) + 0.01, l1 + l2 - 0.01);
    const double base = detmath::atan2_turns(dy, du);
    const double c = std::clamp((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1.0, 1.0);
    const double alpha = detmath::acos_turns(c);
    // for a limb hanging down (base ~ 1/4 turn), +alpha turns the knee toward -u
    a1 = base + (bend < 0 ? alpha : -alpha);
    const double ku = hu + l1 * detmath::cos_turns(a1), ky = hy + l1 * detmath::sin_turns(a1);
    a2 = detmath::atan2_turns(fy - ky, fu - ku);
}

// --- rasterization -------------------------------------------------------------

void rasterize_chain(const SpriteModel& m, const ChainDesc& c, const ChainPose& p, std::vector<ChainCell>& out) {
    out.clear();
    const int W = m.width;
    const double mid = (W - 1) * 0.5;
    // joints of the left-hand geometry
    Pt j[5];
    j[0] = Pt{c.root_u + p.root_du * (c.side > 0 ? -1.0 : 1.0), c.root_y + p.root_dy};
    for (int k = 0; k < c.n; ++k) {
        const Pt d = dir(p.angle[k]);
        const double l = c.len[k] * p.len_scale[k];
        j[k + 1] = Pt{j[k].u + d.u * l, j[k].y + d.y * l};
    }
    const Ramps& R = m.ramps;
    // light (left-hand geometry; mirrored chains use the mirrored light so
    // symmetric light gives symmetric chains)
    double lx = m.light == Light::Top ? 0.0 : -1.0, ly = -1.0, lz = 1.2;
    if (c.side > 0) lx = -lx;
    const double ln = std::sqrt(lx * lx + ly * ly + lz * lz);
    lx /= ln;
    ly /= ln;
    lz /= ln;
    const bool tip_accent = c.kind == AppendageKind::Horn || c.kind == AppendageKind::Antenna;
    const auto shade = [&](double nx, double ny, double nz, double along) {
        const double ndl = nx * lx + ny * ly + nz * lz;
        const double s = std::clamp(0.08 + 0.72 * std::max(0.0, (ndl + 0.3) / 1.3), 0.0, 1.0);
        if (tip_accent && along > 0.8) return ramp_pick(R.accent, s);
        return ramp_pick(R.body, s * 0.85);  // a little darker: it is behind the body
    };

    // classic-coloured creatures: coloured from the cells afterwards
    const bool classic = !m.smooth_shading;
    thread_local std::vector<float> along_of;
    along_of.clear();
    const auto emit = [&](int x, int y, uint32_t rgba, double along) {
        const int xx = c.side > 0 ? W - 1 - x : x;
        out.push_back(ChainCell{static_cast<int16_t>(xx), static_cast<int16_t>(y), rgba});
        if (classic) along_of.push_back(static_cast<float>(along));
    };

    double rmax = 0;
    for (int k = 0; k <= c.n; ++k) rmax = std::max(rmax, c.rad[k]);
    if (rmax >= 0.75) {
        // tapered capsules: cell centres inside the union
        double u0 = 1e30, y0 = 1e30, u1 = -1e30, y1 = -1e30;
        for (int k = 0; k <= c.n; ++k) {
            u0 = std::min(u0, j[k].u);
            u1 = std::max(u1, j[k].u);
            y0 = std::min(y0, j[k].y);
            y1 = std::max(y1, j[k].y);
        }
        const int x0 = round_u(u0 - rmax - 1, W), x1 = round_u(u1 + rmax + 1, W);
        const int yy0 = static_cast<int>(std::floor(y0 - rmax - 1)), yy1 = static_cast<int>(std::ceil(y1 + rmax + 1));
        for (int y = yy0; y <= yy1; ++y)
            for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) {
                const double u = x - mid;
                double best = 1e30, bt = 0, bd = 0, br = 1;
                int bk = 0;
                Pt bperp{0, 0};
                for (int k = 0; k < c.n; ++k) {
                    const double vu = j[k + 1].u - j[k].u, vy = j[k + 1].y - j[k].y;
                    const double len2 = vu * vu + vy * vy;
                    double t = len2 > 0 ? ((u - j[k].u) * vu + (y - j[k].y) * vy) / len2 : 0;
                    t = std::clamp(t, 0.0, 1.0);
                    const double pu = u - (j[k].u + t * vu), py = y - (j[k].y + t * vy);
                    const double d = std::sqrt(pu * pu + py * py);
                    const double r = c.rad[k] + (c.rad[k + 1] - c.rad[k]) * t;
                    if (d - r < best) {
                        best = d - r;
                        bt = t;
                        bd = d;
                        br = r;
                        bk = k;
                        bperp = d > 1e-9 ? Pt{pu / d, py / d} : Pt{0, 0};
                    }
                }
                if (best >= 0) continue;
                const double nd = std::min(1.0, bd / std::max(br, 1e-6));
                const double nz = std::sqrt(std::max(0.0, 1 - nd * nd));
                const double along = (bk + bt) / c.n;
                emit(x, y, classic ? 0u : shade(bperp.u * nd, bperp.y * nd, nz, along), along);
            }
        if (classic) classic_chain_colors(m, tip_accent, along_of, out);
        return;
    }
    // thin: a pixel-perfect polyline
    double pu[5], py[5];
    for (int k = 0; k <= c.n; ++k) {
        pu[k] = j[k].u;
        py[k] = j[k].y;
    }
    std::vector<std::pair<int, int>> line;
    thin_polyline(pu, py, c.n + 1, W, line);
    for (std::size_t i = 0; i < line.size(); ++i) {
        const double along = line.size() > 1 ? static_cast<double>(i) / (line.size() - 1) : 0.0;
        emit(line[i].first, line[i].second, classic ? 0u : shade(0, 0, 1, along), along);
    }
    if (classic) classic_chain_colors(m, tip_accent, along_of, out);
}

// --- placement -----------------------------------------------------------------

namespace {

// lowest / highest / outermost body cell helpers on the main body
struct BodyScan {
    const SpriteModel& m;
    int part;
    bool in(int x, int y) const { return m.label_at(x, y) == part; }
};

void push_chain(SpriteModel& m, ChainDesc c, bool mirrored_pair) {
    for (int side : {-1, 1}) {
        if (!mirrored_pair && side > 0) break;
        ChainDesc d = c;
        d.side = mirrored_pair ? side : -1;
        // legs alternate (left/right half a cycle apart); everything else
        // moves mirror-symmetrically
        if (side > 0 && d.kind == AppendageKind::Leg) d.phase += 0.5;
        Part part;
        part.kind = PartKind::Chain;
        part.z = -1;
        part.outline = m.outline;
        part.parent = static_cast<int16_t>(d.parent);
        part.chain = static_cast<int16_t>(m.chains.size());
        if (d.parent >= 0) {
            part.outline_lit = m.parts[d.parent].outline_lit;
            part.outline_shadow = m.parts[d.parent].outline_shadow;
            part.lifetime = m.parts[d.parent].lifetime;
        }
        d.part = static_cast<int>(m.parts.size());
        m.parts.push_back(std::move(part));
        m.chains.push_back(d);
    }
}

double scale_to_fit(const SpriteModel& m, const ChainDesc& c) {
    // shrink the chain if its rest pose would leave the sprite area
    const double mid = (m.width - 1) * 0.5;
    double u = c.root_u, y = c.root_y, worst = 1;
    for (int k = 0; k < c.n; ++k) {
        u += c.len[k] * detmath::cos_turns(c.rest[k]);
        y += c.len[k] * detmath::sin_turns(c.rest[k]);
        const double r = c.rad[k + 1] + 0.5;
        const double over_u = (-mid - 0.5) - (u - r), over_y0 = 0 - (y - r), over_y1 = (y + r) - (m.height - 0.5);
        const double total = std::max({over_u, over_y0, over_y1});
        if (total > 0) {
            double reach = 0;
            for (int q = 0; q <= k; ++q) reach += c.len[q];
            worst = std::min(worst, std::max(0.2, (reach - total) / reach));
        }
    }
    return worst;
}

}  // namespace

void add_appendages(SpriteModel& m, const BodyPlanData* plan) {
    if (m.main_body < 0 || m.width < 20 || m.height < 20) return;
    if (m.ramps.body.empty()) return;  // the pipeline builds ramps first
    FeatureRng rng(m.seed, salt("appendage"));
    const int W = m.width, H = m.height;
    const double mid = (W - 1) * 0.5;
    const int mb = m.main_body;
    // copies: adding chains appends to m.parts, which may reallocate
    struct BodyInfo {
        Box box;
        Vec2 centroid;
    };
    const BodyInfo body{m.parts[mb].box, m.parts[mb].centroid};
    const BodyScan scan{m, mb};
    const BodyPlan kind = plan ? plan->plan : BodyPlan::Classic;
    auto R = [&](double lo, double hi) { return rng.range(lo, hi); };

    // column helpers (left half)
    auto lowest = [&](int x) {
        for (int y = H - 1; y >= 0; --y)
            if (scan.in(x, y)) return y;
        return -1;
    };
    auto highest = [&](int x) {
        for (int y = 0; y < H; ++y)
            if (scan.in(x, y)) return y;
        return -1;
    };
    auto leftmost = [&](int y) {
        for (int x = 0; x <= static_cast<int>(mid); ++x)
            if (scan.in(x, y)) return x;
        return -1;
    };
    const double thick = std::max(1.0, 0.032 * std::min(W, H));

    // legs (front view): hips at the bottom of the body, feet on a ground line
    const auto add_legs = [&](int pairs) {
        const int bw = body.box.w();
        for (int i = 0; i < pairs; ++i) {
            const bool back = pairs == 2 && i == 1;
            const double frac = pairs == 2 ? (back ? 0.62 : 0.30) : R(0.28, 0.45);
            const int x = std::clamp(static_cast<int>(std::lround(mid - frac * bw * 0.5)), 0, static_cast<int>(mid));
            const int y = lowest(x);
            if (y < 0) continue;
            ChainDesc c;
            c.kind = AppendageKind::Leg;
            c.parent = mb;
            c.root_u = x - mid;
            c.root_y = scan.in(x, y - 1) ? y - 1.0 : y;  // one cell inside when possible
            const double room = H - 1.5 - c.root_y;
            if (room < 3) continue;
            const double total = std::min(room, R(0.18, 0.28) * H) * (back ? 0.85 : 1.0);
            c.n = 2;
            c.len[0] = total * 0.5;
            c.len[1] = total * 0.5;
            c.rad[0] = thick * 1.3;
            c.rad[1] = thick * 1.0;
            c.rad[2] = thick * 0.9;
            c.rest[0] = 0.25 + 4 * kTurnDeg;  // straight down, slightly outward
            c.rest[1] = 0.25 - 2 * kTurnDeg;
            c.ground_y = c.root_y + total * 0.97;
            c.behind = back;
            c.phase = back ? 0.5 : 0.0;  // trot: front-left with back-right
            push_chain(m, c, true);
        }
    };
    // antennae: from the top of the body, up and outward
    const auto add_antennae = [&](int segs) {
        const int bw = body.box.w();
        const int x = std::clamp(static_cast<int>(std::lround(mid - R(0.10, 0.25) * bw)), 0, static_cast<int>(mid));
        const int y = highest(x);
        if (y < 0) return;
        ChainDesc c;
        c.kind = AppendageKind::Antenna;
        c.parent = mb;
        c.root_u = x - mid;
        c.root_y = scan.in(x, y + 1) ? y + 1.0 : y;
        c.n = segs;
        const double total = std::min(c.root_y - 1.0, R(0.15, 0.25) * H);
        if (total < 3) return;
        for (int k = 0; k < segs; ++k) {
            c.len[k] = total / segs;
            c.rest[k] = 0.75 - (R(15, 35) + 12.0 * k) * kTurnDeg;  // up, curling outward (-u)
        }
        for (int k = 0; k <= segs; ++k) c.rad[k] = 0.5;
        c.rad[segs] = 0.5;
        push_chain(m, c, true);
    };
    const auto add_horns = [&]() {
        const int bw = body.box.w();
        const int x = std::clamp(static_cast<int>(std::lround(mid - R(0.15, 0.3) * bw)), 0, static_cast<int>(mid));
        const int y = highest(x);
        if (y < 0) return;
        ChainDesc c;
        c.kind = AppendageKind::Horn;
        c.parent = mb;
        c.root_u = x - mid;
        c.root_y = scan.in(x, y + 1) ? y + 1.0 : y;
        c.n = 2;
        const double total = std::min(c.root_y - 0.5, R(0.10, 0.18) * H);
        if (total < 2.5) return;
        c.len[0] = total * 0.55;
        c.len[1] = total * 0.45;
        c.rad[0] = thick * 1.4;
        c.rad[1] = thick * 0.9;
        c.rad[2] = 0.55;
        c.rest[0] = 0.75 - R(15, 40) * kTurnDeg;
        c.rest[1] = c.rest[0] - R(15, 45) * kTurnDeg;
        push_chain(m, c, true);
    };
    // insect legs: three pairs from the thorax, seen from above
    const auto add_insect_legs = [&]() {
        const double thy = plan ? plan->thorax_y : body.centroid.y;
        const double thh = plan ? plan->thorax_h : 0.2 * body.box.h();
        // segment directions: 0.5 turn points left; +angle turns toward the
        // head (up). front legs reach forward, hind legs back.
        const double hip_deg[3] = {40, 5, -35}, knee_deg[3] = {25, -25, -25};
        for (int k = 0; k < 3; ++k) {
            const int y = static_cast<int>(std::lround(thy + (k - 1) * 0.45 * thh));
            const int x = leftmost(y);
            if (x < 0) continue;
            ChainDesc c;
            c.kind = AppendageKind::Leg;
            c.parent = mb;
            c.root_u = x - mid + (scan.in(x + 1, y) ? 1.0 : 0.0);
            c.root_y = y;
            c.n = 2;
            const double total = R(0.26, 0.36) * W;
            c.len[0] = total * 0.45;
            c.len[1] = total * 0.55;
            c.rad[0] = c.rad[1] = c.rad[2] = 0.5;
            c.rest[0] = 0.5 + hip_deg[k] * kTurnDeg;
            c.rest[1] = c.rest[0] + knee_deg[k] * kTurnDeg;  // knee bent along the leg
            c.phase = (k % 2) ? 0.5 : 0.0;  // tripod groups
            const double s = scale_to_fit(m, c);
            c.len[0] *= s;
            c.len[1] *= s;
            push_chain(m, c, true);
        }
    };
    const auto add_tentacles = [&]() {
        const int per_side = 1 + rng.below(2);
        const int bw = body.box.w();
        for (int i = 0; i < per_side; ++i) {
            const int x = std::clamp(static_cast<int>(std::lround(mid - (0.15 + 0.3 * i + R(0, 0.1)) * bw * 0.5 * 1.6)),
                                     0, static_cast<int>(mid));
            const int y = lowest(x);
            if (y < 0) continue;
            ChainDesc c;
            c.kind = AppendageKind::Tentacle;
            c.parent = mb;
            c.root_u = x - mid;
            c.root_y = scan.in(x, y - 1) ? y - 1.0 : y;
            c.n = 4;
            const double room = H - 1.5 - c.root_y;
            if (room < 4) continue;
            const double total = std::min(room, R(0.25, 0.4) * H);
            for (int k = 0; k < 4; ++k) {
                c.len[k] = total / 4;
                c.rest[k] = 0.25 + (2 + 3.0 * k) * kTurnDeg;
            }
            c.rad[0] = thick * 1.2;
            c.rad[1] = thick * 1.0;
            c.rad[2] = thick * 0.8;
            c.rad[3] = 0.7;
            c.rad[4] = 0.5;
            c.phase = R(0, 1);
            push_chain(m, c, true);
        }
    };

    switch (kind) {
        case BodyPlan::Beast:
            add_legs(rng.chance(0.5) ? 2 : 1);
            if (rng.chance(0.3)) add_antennae(2);
            else if (rng.chance(0.3)) add_horns();
            break;
        case BodyPlan::Insect:
            add_insect_legs();
            add_antennae(3);
            break;
        case BodyPlan::Jelly:
            add_tentacles();
            break;
        case BodyPlan::Blob:
            if (rng.chance(0.5)) add_antennae(2);
            break;
        case BodyPlan::Flyer:
            if (rng.chance(0.5)) add_legs(1);
            if (rng.chance(0.4)) add_antennae(2);
            break;
        default:  // classic shapes
            if (rng.chance(0.6)) add_legs(1);
            if (rng.chance(0.35)) add_antennae(2);
            break;
    }
}

}  // namespace spritegen
