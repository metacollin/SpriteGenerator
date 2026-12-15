// Tile generator: machines generated whole from a seed (see objects.hpp): no
// particular machine, but one that reads as one.
//
// A small grammar, driven by the seed and the rectangle, chooses a body (a
// box, an upright drum, or a drum lying east and west) and up to two more
// volumes: a pair of side boxes or drums, something on top (a dome, a cone, a
// hopper, a housing, a lean pipe stack) or a plinth under it all. Every volume
// stands on the line from north to south through the middle of the
// rectangle, or has its mirror image across it.
//
// The faces that show (the south faces of boxes, the fronts of drums) are cut
// into cells a quarter of a tile wide, in rows. Which cells hold something is
// a row of an elementary automaton that treats its left and its right
// neighbour alike (rule 90 or 150), run down the rows from a start that is its
// own mirror image, as the windows of a front are; what a run of live cells
// holds depends on its length, on its row and on whether it stands on the
// middle, never on its side. So every row is its own mirror image. A run of
// three or more is a grille of louvres, a seam of rivets or a bank of meters;
// a run on the middle is a meter, a hatch, or (once, in the middle column) a
// valve with a hand wheel; a pair of short runs off the middle are pipes or
// straps, never two round things or two lone meters side by side, which would
// look back like a pair of eyes.
//
// The plan is made in metres, on the ground of the rectangle (a tile a metre
// across and two back, as what stands is seen with its tops at a half), so a
// machine is the same at every size of tile; it is drawn anew for each.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"

namespace spritegen::tiles::building_detail {

namespace {

using Plan = MachinePlan;

int cell(double v) { return static_cast<int>(std::floor(v)); }

// Lengths of the plan are kept to 64ths of a tile, so that mirror images are exact at every size of tile.
double q64(double v) { return std::round(v * 64.0) / 64.0; }

// The cells of a face of n columns and m rows: a row of the automaton for each row, from a start of its own bits.
std::vector<uint8_t> live_cells(int n, int m, int rule, int skip, uint64_t bits) {
    std::vector<uint8_t> out(static_cast<std::size_t>(std::max(0, n * m)), 0);
    for (int r = 0; r < m; ++r) {
        const std::vector<uint8_t> row = symmetric_row(n, rule, skip + r, bits);
        for (int c = 0; c < n; ++c) out[static_cast<std::size_t>(r) * n + c] = row[static_cast<std::size_t>(c)];
    }
    return out;
}

// What the live cells of a face hold, run by run; `middle` says whether the face stands on the middle (only there
// may a valve or a lone meter be), `edge_pipe` whether a pipe at the edge of a row joins a side volume (then it is a
// join, drawn by the plan's pipes). Valves: at most one in all the machine.
void fill_cells(Plan::Face& f, bool middle, uint64_t salt, bool& valve_left, int face_index, Plan& plan) {
    const int n = f.cols, m = f.rows;
    for (int r = 0; r < m; ++r) {
        const int kind = static_cast<int>(hash3(salt, r, 5) % 3);  // what this row holds: the same all along it
        std::vector<uint8_t> live(static_cast<std::size_t>(n));
        for (int c = 0; c < n; ++c) live[static_cast<std::size_t>(c)] = f.cells[static_cast<std::size_t>(r) * n + c];
        // the runs of live cells; a pair of short runs off the middle, alone in their row, is drawn together into one
        // run across the middle where the gap between them is small (two lone things side by side read as eyes)
        std::vector<std::pair<int, int>> runs;
        for (int c = 0; c < n;) {
            if (!live[static_cast<std::size_t>(c)]) {
                ++c;
                continue;
            }
            int e = c;
            while (e + 1 < n && live[static_cast<std::size_t>(e + 1)]) ++e;
            runs.push_back({c, e});
            c = e + 1;
        }
        if (runs.size() == 2 && runs[0].first + runs[1].second == n - 1 && runs[0].second - runs[0].first < 2 && runs[1].first - runs[0].second - 1 <= 2) {
            for (int c = runs[0].first; c <= runs[1].second; ++c) live[static_cast<std::size_t>(c)] = 1;
            runs = {{runs[0].first, runs[1].second}};
        }
        for (int c = 0; c < n; ++c) f.cells[static_cast<std::size_t>(r) * n + c] = Plan::panel;
        for (const auto& [a, e] : runs) {
            const int len = e - a + 1;
            const bool centred = a + e == n - 1;
            uint8_t what = Plan::panel;
            if (!middle || !centred) {
                // a face beside the middle (its mirror image is the other side's), or a pair of runs off the middle:
                // nothing that could look back as one of a pair of eyes: grilles of three cells and more, straps of
                // rivets, pipes
                what = len >= 3 ? (kind == 0 ? Plan::louvres : Plan::rivets) : (len == 1 && centred == false ? Plan::pipe : Plan::rivets);
            } else if (len >= 3) {
                what = kind == 0 ? Plan::louvres : (kind == 1 ? Plan::rivets : Plan::meter);  // a bank of meters is three or more
            } else if (len == 2) {
                what = Plan::hatch;  // one wide door, never two meters side by side
            } else if (n % 2 == 1 && valve_left && kind != 2) {
                what = Plan::valve;
                valve_left = false;
                plan.valve_face = face_index, plan.valve_row = r, plan.valve_col = a;
            } else {
                what = kind == 1 ? Plan::hatch : Plan::meter;
            }
            for (int c = a; c <= e; ++c) f.cells[static_cast<std::size_t>(r) * n + c] = what;
        }
    }
    // a pipe runs up a face for two rows at least (a pipe of one cell would read as a dash); a lone one is left plain
    std::vector<uint8_t> was = f.cells;
    for (int r = 0; r < m; ++r)
        for (int c = 0; c < n; ++c) {
            const auto at = [&](int rr) { return rr >= 0 && rr < m && was[static_cast<std::size_t>(rr) * n + c] == Plan::pipe; };
            if (at(r) && !at(r - 1) && !at(r + 1)) f.cells[static_cast<std::size_t>(r) * n + c] = Plan::panel;
        }
}

}  // namespace

namespace {

// The plan of a machine in a craft's grammar (see MachineStyle): its body by the craft's weights, its proportions, its
// sides and its plinth by how often the craft has them, what stands on top by its weights, its faces by its automaton,
// mirrored or not; lights, a core, pipes, a wheel and fans that turn. Nothing here binds it to look like no face: that
// is a rule of the hand-made machine.
MachinePlan plan_styled(const Building& b, const MachineStyle& st) {
    Plan p;
    p.w = b.w, p.h = b.h;
    p.styled = true;
    p.cell = q64(std::clamp(st.cell, 0.125, 0.5));
    p.light_ink = st.light;
    p.rule = st.rule;
    const double W = b.w, H = b.h, mid0 = W / 2, cs = p.cell;
    FeatureRng rng(b.seed, salt("machine_style"));
    // every draw in a fixed order, whatever is made of it
    const double r_body = rng.uniform(), r_bw = rng.uniform(), r_bd = rng.uniform(), r_bh = rng.uniform(), r_sw = rng.uniform(), r_sh = rng.uniform();
    const double r_gap = rng.uniform(), r_top = rng.uniform(), r_top2 = rng.uniform(), r_plinth = rng.uniform(), r_mirror = rng.uniform(), r_sides = rng.uniform();
    const double r_core = rng.uniform(), r_wheel = rng.uniform(), r_fan = rng.uniform(), r_off = rng.uniform(), r_side_way = rng.uniform();
    const uint64_t cell_bits = rng.next();
    p.mirrored = r_mirror < st.mirror;
    const bool wheel_turns = r_wheel < st.wheel, fans = r_fan < st.fan;
    p.turning = wheel_turns || fans;
    // the body, by the craft's weights
    const double all = std::max(1e-9, st.box + st.upright + st.lying);
    const int body = r_body * all < st.box ? 0 : (r_body * all < st.box + st.upright ? 1 : 2);
    const bool sides_wanted = r_sides < st.sides && W >= 2, plinth = r_plinth < st.plinth;
    const double ph = plinth ? q64(0.12 + 0.1 * r_plinth / std::max(0.01, st.plinth)) : 0.0;
    const double front = H - 0.0625, back = -H + 0.125, D = front - back;
    // (not mirrored: the body stands aside of the middle, and has a side on one side only)
    const double mid = p.mirrored ? mid0 : q64(mid0 + (r_off - 0.5) * 0.3 * W);
    double sw = 0, gap = 0;
    double bw = q64(std::clamp(W * (st.wide + 0.3 * (r_bw - 0.5)), 0.375, W - 0.125));
    bool sides = sides_wanted;
    if (sides) {
        sw = q64(0.25 + 0.3 * r_sw);
        gap = q64(0.0625 + 0.0625 * r_gap);
        const double room = p.mirrored ? W - 2 * (sw + gap) - 0.125 : W - (sw + gap) - 0.125;
        bw = q64(std::min(bw, room));
        if (bw < 0.375) sides = false, bw = q64(std::clamp(W * st.wide, 0.375, W - 0.125));
    }
    double bd = q64(std::clamp(D * (st.deep + 0.25 * (r_bd - 0.5)), 0.25, D));
    const double small = std::min(W, 2 * H);
    Plan::Volume v;
    v.role = Plan::body;
    v.z0 = ph;
    const double cx = std::clamp(mid, bw / 2 + 0.0625, W - bw / 2 - 0.0625);
    if (body == 0) {
        v.kind = Plan::box;
        v.x0 = q64(cx - bw / 2), v.x1 = q64(cx + bw / 2);
        v.y1 = front, v.y0 = front - bd;
        v.z1 = v.z0 + q64(std::clamp((0.6 + r_bh * (0.8 + 0.5 * small)) * st.tall, 0.375, 3.4));
    } else if (body == 1) {
        const double d = q64(std::min(bw, bd));
        v.kind = Plan::upright;
        v.x0 = q64(cx - d / 2), v.x1 = q64(cx + d / 2);
        v.y1 = front, v.y0 = front - d;
        v.z1 = v.z0 + q64(std::clamp((0.7 + r_bh * (0.9 + 0.5 * small)) * st.tall, 0.375, 3.4));
        bw = d, bd = d;
    } else {
        const double d = q64(std::clamp(std::min({bd, 1.5 * st.tall, std::max(0.5, bw * 0.75)}), 0.25, 2.0));
        v.kind = Plan::lying;
        v.x0 = q64(cx - bw / 2), v.x1 = q64(cx + bw / 2);
        v.y1 = front, v.y0 = front - d;
        v.z0 = ph + q64(0.12 + 0.12 * r_bh);
        v.z1 = v.z0 + d;
        bd = d;
    }
    v.mirror = 0;
    p.volumes.push_back(v);
    const Plan::Volume bodyv = v;
    const double body_h = bodyv.z1 - bodyv.z0;
    if (sides) {
        const double sh = q64(std::max(0.375, body_h * (0.3 + 0.5 * r_sh)) + (bodyv.kind == Plan::lying ? bodyv.z0 - ph : 0.0));
        const double sd = q64(std::min(bd, std::max(0.375, bd * (0.55 + 0.4 * r_sw))));
        std::vector<double> ways = {1.0, -1.0};
        if (!p.mirrored) ways = {r_side_way < 0.5 ? 1.0 : -1.0};
        const int first = static_cast<int>(p.volumes.size());
        for (const double side : ways) {
            Plan::Volume sv;
            sv.kind = bodyv.kind == Plan::upright ? Plan::upright : Plan::box;
            sv.role = Plan::side;
            const double inner = (side > 0 ? bodyv.x1 : bodyv.x0) + side * gap, outer = inner + side * sw;
            sv.x0 = q64(std::max(0.0625, std::min(inner, outer))), sv.x1 = q64(std::min(W - 0.0625, std::max(inner, outer)));
            if (sv.x1 - sv.x0 < 0.25) continue;
            const double depth = sv.kind == Plan::upright ? sv.x1 - sv.x0 : sd;
            sv.y1 = front, sv.y0 = front - depth;
            sv.z0 = ph, sv.z1 = ph + sh;
            sv.mirror = p.mirrored && ways.size() == 2 ? first + (side > 0 ? 1 : 0) : static_cast<int>(p.volumes.size());
            p.volumes.push_back(sv);
        }
        if (p.mirrored && p.volumes.size() == static_cast<std::size_t>(first) + 2) p.volumes[static_cast<std::size_t>(first)].mirror = first + 1, p.volumes[static_cast<std::size_t>(first) + 1].mirror = first;
        else
            for (std::size_t k = static_cast<std::size_t>(first); k < p.volumes.size(); ++k) p.volumes[k].mirror = static_cast<int>(k);
    }
    // what stands on top, by the craft's weights
    {
        double total = 0;
        for (const double t : st.tops) total += std::max(0.0, t);
        int kind = 0;
        double run = 0;
        for (int k = 0; k < 8; ++k) {
            run += std::max(0.0, st.tops[k]);
            if (r_top * total < run) {
                kind = k;
                break;
            }
        }
        if (total <= 0) kind = 0;
        const double tcx = (bodyv.x0 + bodyv.x1) / 2, cy = (bodyv.y0 + bodyv.y1) / 2, around = std::min(bw, bd);
        const double off = p.mirrored ? 0.0 : q64((r_off - 0.5) * 0.4 * bw);
        Plan::Volume t;
        t.role = Plan::top;
        t.mirror = static_cast<int>(p.volumes.size());
        const double sink = bodyv.kind == Plan::lying ? q64((bodyv.z1 - bodyv.z0) * 0.12) : 0.0;
        if (kind == 1 || kind == 2) {
            const double r = q64(bodyv.kind == Plan::upright ? around / 2 : around * 0.4);
            t.kind = kind == 1 ? Plan::dome : Plan::cone;
            t.x0 = tcx + off - r, t.x1 = tcx + off + r, t.y0 = cy - r, t.y1 = cy + r;
            t.z0 = bodyv.z1 - sink, t.z1 = t.z0 + q64(r * (kind == 1 ? 0.3 + 0.4 * r_top2 : 0.5 + 0.8 * r_top2));
        } else if (kind == 3) {
            const double r = q64(around * (0.3 + 0.15 * r_top2));
            t.kind = Plan::hopper;
            t.x0 = tcx + off - r, t.x1 = tcx + off + r, t.y0 = cy - r, t.y1 = cy + r;
            t.z0 = bodyv.z1 - sink, t.z1 = t.z0 + q64(0.3 + 0.4 * r_top2);
        } else if (kind == 4) {
            const double hw = q64(bw * (0.25 + 0.2 * r_top2)), hd = q64(bd * (0.2 + 0.15 * r_top2));
            t.kind = Plan::box;
            t.role = Plan::housing;
            t.x0 = tcx + off - hw, t.x1 = tcx + off + hw;
            t.y0 = q64(bodyv.y0 + 0.0625), t.y1 = t.y0 + 2 * hd;
            t.z0 = bodyv.z1 - sink, t.z1 = t.z0 + sink + q64(0.25 + 0.3 * r_top2);
        } else if (kind == 5) {
            const double r = q64(0.0625 + 0.06 * r_top2);
            t.kind = Plan::stack;
            t.x0 = tcx + off - r, t.x1 = tcx + off + r;
            const double sy = q64(bodyv.y0 + bd * 0.35);
            t.y0 = sy - r, t.y1 = sy + r;
            t.z0 = bodyv.z1 - sink, t.z1 = bodyv.z1 + q64(0.5 + 0.8 * r_top2);
        } else if (kind == 6) {
            const double r = q64(std::min(0.6, around * (0.35 + 0.2 * r_top2)));
            t.kind = Plan::dish;
            t.x0 = tcx + off - r, t.x1 = tcx + off + r, t.y0 = cy - r * 0.5, t.y1 = cy + r * 0.5;
            t.z0 = bodyv.z1 - sink, t.z1 = t.z0 + q64(r * 1.4);
        } else if (kind == 7) {
            const double r = q64(std::min(0.7, std::max(0.25, around * (0.35 + 0.25 * r_top2))));
            t.kind = Plan::wheel;
            t.x0 = tcx + off - r, t.x1 = tcx + off + r, t.y0 = cy - 0.0625, t.y1 = cy + 0.0625;
            t.z0 = bodyv.z1 - sink, t.z1 = t.z0 + 2 * r;
        }
        if (kind != 0) {
            t.x0 = q64(std::max(0.0625, t.x0)), t.x1 = q64(std::min(W - 0.0625, t.x1));
            if (!p.mirrored && off != 0) t.mirror = static_cast<int>(p.volumes.size());
            p.volumes.push_back(t);
        }
    }
    if (plinth) {
        double x0 = W, x1 = 0, y0 = front;
        for (const Plan::Volume& u : p.volumes) x0 = std::min(x0, u.x0), x1 = std::max(x1, u.x1), y0 = std::min(y0, u.y0);
        Plan::Volume l;
        l.kind = Plan::box;
        l.role = Plan::plinth;
        l.x0 = std::max(0.0625, q64(x0 - 0.0625)), l.x1 = std::min(W - 0.0625, q64(x1 + 0.0625));
        l.y0 = std::max(back - 0.0625, y0 - 0.0625), l.y1 = H - 0.03125;
        l.z0 = 0, l.z1 = ph;
        l.mirror = static_cast<int>(p.volumes.size());
        p.volumes.push_back(l);
    }
    // the faces and their cells
    uint64_t bits = cell_bits;
    for (std::size_t k = 0; k < p.volumes.size(); ++k) {
        const Plan::Volume& u = p.volumes[k];
        if (u.role == Plan::plinth || u.kind == Plan::dome || u.kind == Plan::cone || u.kind == Plan::hopper || u.kind == Plan::stack || u.kind == Plan::dish || u.kind == Plan::wheel) continue;
        Plan::Face f;
        f.volume = static_cast<int>(k);
        const double margin = 0.0625;
        if (u.kind == Plan::box) {
            f.cols = cell((u.x1 - u.x0 - 2 * margin) / cs + 1e-9);
            f.rows = cell((u.z1 - u.z0 - 2 * margin) / cs + 1e-9);
            const double fx = (u.x0 + u.x1) / 2;
            f.u0 = fx - f.cols * cs / 2, f.u1 = fx + f.cols * cs / 2;
            f.v1 = u.z1 - margin, f.v0 = f.v1 - f.rows * cs;
        } else if (u.kind == Plan::upright) {
            const double r = (u.x1 - u.x0) / 2, arc = 2 * r * 0.96;
            f.cols = cell(arc / cs + 1e-9);
            f.rows = cell((u.z1 - u.z0 - 2 * margin) / cs + 1e-9);
            f.u0 = -f.cols * cs / 2, f.u1 = -f.u0;
            f.v1 = u.z1 - margin, f.v0 = f.v1 - f.rows * cs;
        } else {
            const double r = (u.z1 - u.z0) / 2, a0 = r * 0.3, a1 = r * 2.2;
            f.cols = cell((u.x1 - u.x0 - 2 * margin) / cs + 1e-9);
            f.rows = cell((a1 - a0) / cs + 1e-9);
            const double fx = (u.x0 + u.x1) / 2;
            f.u0 = fx - f.cols * cs / 2, f.u1 = fx + f.cols * cs / 2;
            f.v0 = a0, f.v1 = a0 + f.rows * cs;
        }
        if (f.cols < 1 || f.rows < 1) continue;
        f.mirror = static_cast<int>(p.faces.size());
        bits = mix64(bits + 0x9E3779B97F4A7C15ull);
        // its cells: rows of the craft's automaton, from a start that is its own mirror image unless it is free
        f.cells.assign(static_cast<std::size_t>(f.cols * f.rows), 0);
        if (p.mirrored && !st.free) {
            f.cells = live_cells(f.cols, f.rows, st.rule, static_cast<int>(bits % 3), mix64(bits));
        } else {
            std::vector<uint8_t> row(static_cast<std::size_t>(f.cols), 0);
            for (int c = 0; c < f.cols; ++c) row[static_cast<std::size_t>(c)] = static_cast<uint8_t>((mix64(bits + static_cast<uint64_t>(c)) >> 7) & 1);
            for (int r = 0; r < f.rows; ++r) {
                for (int c = 0; c < f.cols; ++c) f.cells[static_cast<std::size_t>(r * f.cols + c)] = row[static_cast<std::size_t>(c)];
                std::vector<uint8_t> next(row.size(), 0);
                for (int c = 0; c < f.cols; ++c) {
                    const int a = c > 0 ? row[static_cast<std::size_t>(c - 1)] : 0, m = row[static_cast<std::size_t>(c)], z = c + 1 < f.cols ? row[static_cast<std::size_t>(c + 1)] : 0;
                    next[static_cast<std::size_t>(c)] = static_cast<uint8_t>((st.rule >> (a * 4 + m * 2 + z)) & 1);
                }
                row.swap(next);
            }
        }
        // what the runs of live cells hold: by their length and their row
        for (int r = 0; r < f.rows; ++r) {
            const int kind = static_cast<int>(hash3(bits, r, 5) % 4);
            for (int c = 0; c < f.cols;) {
                if (!f.cells[static_cast<std::size_t>(r * f.cols + c)]) {
                    ++c;
                    continue;
                }
                int e = c;
                while (e + 1 < f.cols && f.cells[static_cast<std::size_t>(r * f.cols + e + 1)]) ++e;
                const int len = e - c + 1;
                uint8_t what = len >= 3 ? (kind == 0 ? Plan::louvres : kind == 1 ? Plan::rivets : kind == 2 ? Plan::meter : Plan::hatch) : (len == 2 ? Plan::hatch : (kind % 2 ? Plan::meter : Plan::pipe));
                if (fans && len >= 2 && kind == 3) what = Plan::fan;
                for (int q = c; q <= e; ++q) f.cells[static_cast<std::size_t>(r * f.cols + q)] = what;
                c = e + 1;
            }
        }
        // its lights: on the first cells of its rows that hold meters or rivets, as many as the craft gives it
        int lights = st.lights;
        for (int r = 0; r < f.rows && lights > 0; ++r)
            for (int c = 0; c < f.cols && lights > 0; ++c) {
                uint8_t& cl = f.cells[static_cast<std::size_t>(r * f.cols + c)];
                if (cl == Plan::meter || cl == Plan::rivets || (cl == Plan::panel && hash3(bits, r, c) % 7 == 0)) cl = Plan::light, --lights;
            }
        p.faces.push_back(f);
    }
    // a core on the body's face
    if (r_core < st.core && !p.faces.empty() && p.faces[0].volume == 0) {
        Plan::Face& f = p.faces[0];
        const bool lying = bodyv.kind == Plan::lying;
        if (lying || f.rows < 2) {
            p.core_cols = std::max(1, f.cols - 2), p.core_col = (f.cols - p.core_cols) / 2, p.core_rows = 1, p.core_row = std::min(f.rows - 1, lying ? 1 : f.rows / 3);
        } else {
            p.core_cols = f.cols % 2 == 1 ? 1 : 2, p.core_col = (f.cols - p.core_cols) / 2, p.core_rows = std::min(f.rows, 2 + static_cast<int>(cell_bits % 3)), p.core_row = (f.rows - p.core_rows) / 2;
        }
        if (p.core_cols > 0 && p.core_rows > 0) {
            p.core_face = 0;
            for (int r = p.core_row; r < p.core_row + p.core_rows; ++r)
                for (int c = p.core_col; c < p.core_col + p.core_cols; ++c) f.cells[static_cast<std::size_t>(r) * f.cols + c] = Plan::core;
        }
    }
    // pipes from the body to its sides, as many as the craft gives it (at rows of the body's face that a side reaches)
    if (sides && !p.faces.empty() && p.faces[0].volume == 0 && bodyv.kind != Plan::lying && p.volumes.size() > 1 && p.volumes[1].role == Plan::side) {
        const Plan::Face& f = p.faces[0];
        int left = st.pipes;
        for (int r = f.rows - 1; r >= 0 && left > 0; --r) {
            const double z = f.v1 - (r + 0.5) * cs;
            for (std::size_t k = 1; k < p.volumes.size() && left > 0; ++k) {
                const Plan::Volume& sv = p.volumes[k];
                if (sv.role != Plan::side || z > sv.z1 - 0.125 || z < sv.z0 + 0.0625) continue;
                const double pr = q64(cs * 0.22);
                const bool east = sv.x0 > bodyv.x0;
                const double from = east ? bodyv.x1 - 0.0625 : sv.x1 - 0.0625, to = east ? sv.x0 + 0.0625 : bodyv.x0 + 0.0625;
                p.pipes.push_back({from, to, front - pr - 0.03125, z, pr, static_cast<int>(p.pipes.size())});
                --left;
            }
        }
    }
    return p;
}

}  // namespace

MachinePlan plan_machine(const Building& b, const MachineStyle* style) {
    if (style) return plan_styled(b, *style);
    Plan p;
    p.w = b.w, p.h = b.h;
    // (its ground in metres: W across, from y = -H at its back to y = H at its front, a tile two metres back)
    const double W = b.w, H = b.h, mid = W / 2;
    FeatureRng rng(b.seed, salt("machine_plan"));
    // every draw in a fixed order, whatever is made of it
    const double r_bw = rng.uniform(), r_bd = rng.uniform(), r_bh = rng.uniform(), r_sw = rng.uniform(), r_sh = rng.uniform(), r_gap = rng.uniform();
    const double r_top = rng.uniform(), r_top2 = rng.uniform(), r_plinth = rng.uniform();
    const int extras = rng.below(10) < 2 ? 0 : (rng.below(10) < 5 ? 1 : 2);
    const int order = rng.below(6);
    p.rule = rng.chance(0.5) ? 90 : 150;
    const uint64_t cell_bits = rng.next();
    const int body = std::clamp(b.shape, 0, 2);
    p.station = b.roof == 1;
    // which extras: of a pair of sides, something on top, a plinth, in an order of the seed
    static const int kOrders[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
    bool sides = false, top = false, plinth = false;
    int taken = 0;
    for (const int e : kOrders[order]) {
        if (taken >= extras) break;
        if (e == 0 && W < 2) continue;  // a pair of sides needs room
        (e == 0 ? sides : (e == 1 ? top : plinth)) = true;
        ++taken;
    }
    // ---- the plinth's height, and the room the volumes stand in
    const double ph = plinth ? q64(0.12 + 0.1 * r_plinth) : 0.0;
    const double front = H - 0.0625, back = -H + 0.125, D = front - back;
    // ---- the body: as wide as the sides leave it, as deep as the rectangle lets it
    double sw = 0, gap = 0;
    double bw = q64(W * (0.6 + 0.3 * r_bw));
    if (sides) {
        sw = q64(0.28 + 0.3 * r_sw);
        gap = q64(0.0625 + 0.0625 * r_gap);
        bw = q64(std::min(W * (0.42 + 0.28 * r_bw), W - 2 * (sw + gap) - 0.125));
        if (bw < 0.5) sides = false, bw = q64(W * (0.6 + 0.3 * r_bw));
    }
    bw = std::min(bw, W - 0.125);
    double bd = q64(D * (0.6 + 0.4 * r_bd));
    Plan::Volume v;
    v.role = Plan::body;
    v.z0 = ph;
    const double small = std::min(W, 2 * H);  // the smaller side of its ground
    if (body == 0) {
        v.kind = Plan::box;
        v.x0 = mid - bw / 2, v.x1 = mid + bw / 2;
        v.y1 = front, v.y0 = front - bd;
        v.z1 = v.z0 + q64(std::clamp(0.6 + r_bh * (0.8 + 0.5 * small), 0.6, 2.4));
    } else if (body == 1) {
        const double d = q64(std::min(bw, bd));
        v.kind = Plan::upright;
        v.x0 = mid - d / 2, v.x1 = mid + d / 2;
        v.y1 = front, v.y0 = front - d;
        v.z1 = v.z0 + q64(std::clamp(0.7 + r_bh * (0.9 + 0.5 * small), 0.7, 2.6));
        bw = d;
        bd = d;
    } else {
        const double d = q64(std::min({bd, 1.5, std::max(0.5, bw * 0.75)}));
        v.kind = Plan::lying;
        v.x0 = mid - bw / 2, v.x1 = mid + bw / 2;
        v.y1 = front, v.y0 = front - d;
        const double saddle = q64(0.12 + 0.12 * r_bh);
        v.z0 = ph + saddle;
        v.z1 = v.z0 + d;
        bd = d;
    }
    v.mirror = 0;
    p.volumes.push_back(v);
    const Plan::Volume bodyv = v;
    const double body_h = bodyv.z1 - bodyv.z0;
    // ---- the pair of sides: boxes beside a box or a lying drum, drums beside an upright drum; their fronts in line
    // with the body's, their tops plain
    if (sides) {
        // lower than the body by half or more, and broad: side volumes as tall and thin as the body would stand like arms
        const double sh = q64(std::max(0.4, body_h * (0.3 + 0.25 * r_sh)) + (bodyv.kind == Plan::lying ? bodyv.z0 - ph : 0.0));
        const double sd = q64(std::min(bd, std::max(0.375, bd * (0.55 + 0.4 * r_sw))));
        for (const double side : {1.0, -1.0}) {
            Plan::Volume s;
            s.kind = bodyv.kind == Plan::upright ? Plan::upright : Plan::box;
            s.role = Plan::side;
            const double inner = mid + side * (bw / 2 + gap), outer = inner + side * sw;
            s.x0 = std::min(inner, outer), s.x1 = std::max(inner, outer);
            const double depth = s.kind == Plan::upright ? sw : sd;
            s.y1 = front, s.y0 = front - depth;
            s.z0 = ph, s.z1 = ph + sh;
            s.mirror = static_cast<int>(p.volumes.size()) + (side > 0 ? 1 : -1);
            p.volumes.push_back(s);
        }
    }
    // ---- something on top, on the middle
    if (top) {
        Plan::Volume t;
        t.role = Plan::top;
        t.mirror = static_cast<int>(p.volumes.size());
        const double cy = (bodyv.y0 + bodyv.y1) / 2;
        const double around = std::min(bw, bd);
        int kind = cell(r_top * 5);  // 0 dome, 1 cone, 2 hopper, 3 housing, 4 stack
        if (kind == 2 && p.station) kind = 3;  // (a station has no hopper of grain: a housing)
        if (kind == 1 && bodyv.kind != Plan::upright) kind = 0;
        if (bodyv.kind == Plan::lying && kind == 0) kind = r_top2 < 0.5 ? 3 : 4;
        if (kind == 0 || kind == 1) {
            const double r = q64(bodyv.kind == Plan::upright ? around / 2 : around * 0.4);
            t.kind = kind == 0 ? Plan::dome : Plan::cone;
            t.x0 = mid - r, t.x1 = mid + r, t.y0 = cy - r, t.y1 = cy + r;
            t.z0 = bodyv.z1, t.z1 = bodyv.z1 + q64(r * (kind == 0 ? 0.3 + 0.25 * r_top2 : 0.5 + 0.35 * r_top2));
        } else if (kind == 2) {
            const double r = q64(around * (0.38 + 0.12 * r_top2));
            t.kind = Plan::hopper;
            t.x0 = mid - r, t.x1 = mid + r, t.y0 = cy - r, t.y1 = cy + r;
            const double sink = bodyv.kind == Plan::lying ? q64((bodyv.z1 - bodyv.z0) * 0.1) : 0.0;
            t.z0 = bodyv.z1 - sink, t.z1 = t.z0 + q64(0.35 + 0.35 * r_top2);
        } else if (kind == 3) {
            // a housing: wide and low, at the back of the top (narrow and at the front it would stand on the body like a head)
            const double hw = q64(bw * (0.3 + 0.12 * r_top2)), hd = q64(bd * (0.2 + 0.1 * r_top2));
            t.kind = Plan::box;
            t.role = Plan::housing;
            t.x0 = mid - hw, t.x1 = mid + hw;
            t.y0 = q64(bodyv.y0 + 0.0625), t.y1 = t.y0 + 2 * hd;
            const double sink = bodyv.kind == Plan::lying ? q64((bodyv.z1 - bodyv.z0) * 0.15) : 0.0;
            t.z0 = bodyv.z1 - sink, t.z1 = t.z0 + sink + q64(0.28 + 0.2 * r_top2);
        } else {
            const double r = q64(0.0625 + 0.04 * r_top2);
            t.kind = Plan::stack;
            t.x0 = mid - r, t.x1 = mid + r;
            const double sy = q64(bodyv.y0 + bd * 0.35);
            t.y0 = sy - r, t.y1 = sy + r;
            t.z0 = bodyv.z1 - (bodyv.kind == Plan::lying ? q64(bd * 0.1) : 0.0), t.z1 = bodyv.z1 + q64(0.6 + 0.6 * r_top2);
        }
        p.volumes.push_back(t);
    }
    // ---- the plinth, under all, a little wider and deeper
    if (plinth) {
        double x0 = mid, y0 = front;
        for (const Plan::Volume& u : p.volumes) x0 = std::min(x0, u.x0), y0 = std::min(y0, u.y0);
        Plan::Volume l;
        l.kind = Plan::box;
        l.role = Plan::plinth;
        l.x0 = std::max(0.0625, x0 - 0.0625), l.x1 = W - l.x0;
        l.y0 = std::max(back - 0.0625, y0 - 0.0625), l.y1 = H - 0.03125;
        l.z0 = 0, l.z1 = ph;
        l.mirror = static_cast<int>(p.volumes.size());
        p.volumes.push_back(l);
    }
    // ---- the faces and their cells (a machine of the station has no valve: its core stands on the middle)
    bool valve_left = !p.station;
    uint64_t bits_salt = cell_bits;
    for (std::size_t k = 0; k < p.volumes.size(); ++k) {
        const Plan::Volume& u = p.volumes[k];
        if (u.role == Plan::plinth || u.kind == Plan::dome || u.kind == Plan::cone || u.kind == Plan::hopper || u.kind == Plan::stack) continue;
        Plan::Face f;
        f.volume = static_cast<int>(k);
        const double margin = 0.0625;
        if (u.kind == Plan::box) {
            f.cols = cell((u.x1 - u.x0 - 2 * margin) / kMachineCell + 1e-9);
            f.rows = cell((u.z1 - u.z0 - 2 * margin) / kMachineCell + 1e-9);
            const double cx = (u.x0 + u.x1) / 2;
            f.u0 = cx - f.cols * kMachineCell / 2, f.u1 = cx + f.cols * kMachineCell / 2;
            f.v1 = u.z1 - margin, f.v0 = f.v1 - f.rows * kMachineCell;
        } else if (u.kind == Plan::upright) {
            const double r = (u.x1 - u.x0) / 2, arc = 2 * r * 0.96;  // from 55 degrees west of the front to as far east
            f.cols = cell(arc / kMachineCell + 1e-9);
            f.rows = cell((u.z1 - u.z0 - 2 * margin) / kMachineCell + 1e-9);
            f.u0 = -f.cols * kMachineCell / 2, f.u1 = -f.u0;
            f.v1 = u.z1 - margin, f.v0 = f.v1 - f.rows * kMachineCell;
        } else {
            // a drum lying east and west: columns along it, rows down its south side from 17 to 126 degrees off its top
            const double r = (u.z1 - u.z0) / 2, a0 = r * 0.3, a1 = r * 2.2;
            f.cols = cell((u.x1 - u.x0 - 2 * margin) / kMachineCell + 1e-9);
            f.rows = cell((a1 - a0) / kMachineCell + 1e-9);
            const double cx = (u.x0 + u.x1) / 2;
            f.u0 = cx - f.cols * kMachineCell / 2, f.u1 = cx + f.cols * kMachineCell / 2;
            f.v0 = a0, f.v1 = a0 + f.rows * kMachineCell;
        }
        if (f.cols < 1 || f.rows < 1) continue;
        // a face and its mirror image share their bits; the start row is mirrored by symmetric_row itself
        const int partner = u.mirror;
        const bool second = partner >= 0 && partner < static_cast<int>(k);
        f.mirror = static_cast<int>(p.faces.size());
        if (second)
            for (std::size_t g = 0; g < p.faces.size(); ++g)
                if (p.faces[g].volume == partner) {
                    f.mirror = static_cast<int>(g);
                    p.faces[g].mirror = static_cast<int>(p.faces.size());
                }
        const bool middle = u.mirror == static_cast<int>(k);
        // the start: bits of the seed, tried afresh a few times until the face is neither bare nor crowded (a fifth
        // to a half of its cells hold something), as calm faces should outnumber busy ones
        Plan::Face best = f;
        bool best_valve = valve_left;
        double best_off = 1e9;
        const Plan before = p;
        Plan best_plan = p;
        for (int attempt = 0; attempt < 8; ++attempt) {
            bits_salt = mix64(bits_salt + 0x9E3779B97F4A7C15ull);
            Plan::Face g = f;
            g.cells = live_cells(g.cols, g.rows, p.rule, static_cast<int>(bits_salt % 3), mix64(bits_salt));
            bool valve = valve_left;
            Plan trial = before;
            fill_cells(g, middle, bits_salt, valve, static_cast<int>(p.faces.size()), trial);
            int held = 0;
            for (const uint8_t c : g.cells) held += c != Plan::panel;
            const double share = static_cast<double>(held) / static_cast<double>(g.cells.size());
            const double off = share < 0.2 ? 0.2 - share : (share > 0.5 ? share - 0.5 : 0.0);
            if (off < best_off) best = g, best_valve = valve, best_off = off, best_plan = trial;
            if (off == 0 || g.cells.size() <= 4) break;
        }
        f = best;
        valve_left = best_valve;
        p.valve_face = best_plan.valve_face, p.valve_row = best_plan.valve_row, p.valve_col = best_plan.valve_col;
        if (second) {
            // the mirror image of its partner's cells (each row is its own mirror image, so they are the same)
            const Plan::Face& o = p.faces[static_cast<std::size_t>(f.mirror)];
            for (int r = 0; r < f.rows; ++r)
                for (int c = 0; c < f.cols; ++c) f.cells[static_cast<std::size_t>(r) * f.cols + c] = o.at(r, o.cols - 1 - c);
        }
        p.faces.push_back(f);
    }
    // ---- the core of a machine of the station: on the body's face, on the middle; a slot (one column, or the two
    // middle ones of a face of an even number, two to four rows high) or a band (a row, three columns and more, the
    // same number off the middle each way). Never round. A drum lying east and west takes a band along it.
    if (p.station && !p.faces.empty() && p.faces[0].volume == 0) {
        Plan::Face& f = p.faces[0];
        const uint64_t h = hash3(b.seed, 0x0c0e, 1);
        const int middle = f.cols % 2 == 1 ? 1 : 2;
        const bool lying = bodyv.kind == Plan::lying, upright = bodyv.kind == Plan::upright;
        // (a band round an upright drum is the front half of an ellipse on the screen: a smile; it takes a slot)
        const bool slot_fits = !lying && f.rows >= 2, band_fits = !upright && f.cols >= 3 && f.rows >= (lying ? 1 : 2);
        bool band = band_fits && (lying || !slot_fits || h % 3 == 0);
        if (band) {
            int n = f.cols - 2 * static_cast<int>((h >> 8) % 2);
            if (n < 3) n = f.cols;
            p.core_cols = n, p.core_col = (f.cols - n) / 2;
            p.core_rows = 1;
            p.core_row = lying ? std::min(f.rows - 1, 1) : std::max(0, f.rows / 3);
        } else if (slot_fits) {
            p.core_cols = middle, p.core_col = (f.cols - middle) / 2;
            p.core_rows = std::min(f.rows, 2 + static_cast<int>((h >> 12) % 3));
            p.core_row = (f.rows - p.core_rows) / 2;
        }
        if (p.core_rows > 0 && p.core_cols > 0) {
            p.core_face = 0;
            for (int r = p.core_row; r < p.core_row + p.core_rows; ++r)
                for (int c = p.core_col; c < p.core_col + p.core_cols; ++c) f.cells[static_cast<std::size_t>(r) * f.cols + c] = Plan::core;
        }
    }
    // ---- pipes that join the body to its sides: a pipe at the edge of a row of the body's face, where a side stands
    // beside it, runs across the gap to it (and its mirror image to the other)
    if (sides && !p.faces.empty() && p.faces[0].volume == 0 && bodyv.kind != Plan::lying) {
        const Plan::Face& f = p.faces[0];
        const Plan::Volume& right = p.volumes[1];
        for (int r = 0; r < f.rows; ++r) {
            if (f.at(r, f.cols - 1) != Plan::pipe) continue;
            const double z = f.v1 - (r + 0.5) * kMachineCell;
            if (z > right.z1 - 0.125 || z < right.z0 + 0.0625) continue;
            const double pr = q64(kMachineCell * 0.22);
            const double edge = bodyv.kind == Plan::upright ? mid + bw * 0.35 : f.u1 - kMachineCell / 2;
            p.pipes.push_back({edge, right.x0 + q64(0.0625), front - pr - 0.03125, z, pr, static_cast<int>(p.pipes.size()) + 1});
            p.pipes.push_back({W - (right.x0 + q64(0.0625)), W - edge, front - pr - 0.03125, z, pr, static_cast<int>(p.pipes.size()) - 1});
        }
    }
    return p;
}

Grid core_waves(uint64_t seed, bool* settled) {
    const auto lively = [](const Grid& g) {
        const Grid next = cyclic(g, kSmokeFrames, 1, true, 1);
        for (std::size_t i = 0; i < g.v.size(); ++i)
            if (next.v[i] != (g.v[i] + 1) % kSmokeFrames) return false;
        return true;
    };
    for (uint64_t attempt = 0; attempt < 32; ++attempt) {
        const Grid g = cyclic(random_states(16, 8, kSmokeFrames, FeatureRng(mix64(seed + attempt), salt("core_waves"))), kSmokeFrames, 1, true, 400);
        if (lively(g)) {
            if (settled) *settled = true;
            return g;
        }
    }
    if (settled) *settled = false;
    Grid plain(16, 8);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 16; ++x) plain.at(x, y) = static_cast<uint8_t>((x + y) % kSmokeFrames);
    return plain;
}

int core_tone(int state) {
    static const int kTone[kSmokeFrames] = {8, 8, 7, 6, 6, 6, 7, 7};
    return kTone[floor_mod(state, kSmokeFrames)];
}

namespace {

// ============================================================== drawing ==

void settle_machine(Building& b, FeatureRng& rng) {
    // the body, as its ground suits it (a tile is a metre across and two back): a long one lies, a square one stands
    const double pick = rng.uniform();
    const int deep = 2 * b.h;
    const double lying = b.w >= 2 * deep ? 0.45 : (b.w > deep ? 0.3 : 0.12), upright = b.w == deep ? 0.4 : 0.22;
    const int body = pick < lying ? 2 : (pick < lying + upright ? 1 : 0);
    if (b.shape < 0) b.shape = body;
    const int metal = rng.below(3);
    if (b.wall < 0) b.wall = metal;
    const int paint = rng.below(4);
    if (b.paint < 0) b.paint = paint;
    // the make is not the seed's to choose: a machine is of the works unless its map says it is of the station, so that
    // a machine left to its seed keeps its look
    if (b.roof < 0) b.roof = 0;
}

struct Ctx {
    const Scale& S;
    const Plan& plan;
    const Building& b;
    const Look& look;
    Metal metal;
    uint8_t coat;
    double T;  // pixels to a tile
    Projection V;  // the view it is drawn in
    // the look of a station: its plating (metal iron: light, copper: dark, brass: light trimmed with hazard yellow), its
    // trim, and the ink of its lights (paint green: lime, blue: cyan, red: crimson, ochre: amber)
    bool station = false;
    uint8_t plate = kHull, trim = kHullDark, light = kCyan;
    const Grid* waves = nullptr;
};

// A point of the skin of a volume: paint (the works), or plating (the station): plates half a tile square, the seam
// between two dark and the edge after it lit (on the faces of boxes and their tops, round a drum and along it; not on
// what is round seen from above, the top of a drum or a dome, where seams would cross in its middle).
Paint skin_at(const Ctx& c, const Surf& f, int extra = 0, bool seams = true) {
    if (!c.station) return paint_at(c.coat, c.metal, f, c.b.seed, c.look, extra);
    if (c.plate == kHullDark) extra -= 1;  // dark plating, a tone darker still
    // (on a top, the plates are as long as they are wide on the ground: half as many rows of the screen, a seam a row)
    const int plate = std::max(4, static_cast<int>(c.T) / 2);
    const bool top = f.face == Face::top;
    const int a = floor_mod(cell(f.u) + 4096, plate), b = top ? floor_mod(cell(c.V.rows_back(f.v)) + 4096, std::max(2, plate / 2)) : floor_mod(cell(f.v) + 4096, plate);
    if (seams && (a == 0 || b == 0)) return Paint{c.plate, f.band + extra - 1};
    if (seams && (a == 1 || b == 1) && !c.S.small()) return Paint{c.plate, f.band + extra + 1};
    if (f.face != Face::top && c.look.weather >= 2 && hash3(c.b.seed ^ 0x5c0ffull, floor_div(cell(f.u) + 1024, 3), floor_div(cell(f.v) + 1024, 2)) % 23 == 0)
        return Paint{c.plate, f.band + extra + 1};  // a scuff that catches the light
    return Paint{c.plate, f.band + extra};
}

// A point of bare metal, a lip or a seam: the machine's metal (the works), or its trim (the station).
Paint trim_at(const Ctx& c, const Surf& f, int extra = 0) {
    if (!c.station) return metal_at(c.metal, f, c.b.seed, c.look, extra);
    if (c.b.wall == 2) return Paint{kHazard, f.band + extra};
    return Paint{c.trim, f.band + extra};
}

// The tone of what glows: at dusk as given, by day two tones less.
int glow(const Look& look, int at_dusk) { return look.dusk ? at_dusk : at_dusk - 2; }

// What a cell of a face shows at a pixel `lu` across it and `lv` down it (in pixels of the screen), of a run from column
// a to e in row `row`, whose cells are ch rows of the screen high (as wide as a cell is on a face that stands; on a drum
// that lies, as many as its row of cells shows).
Paint cell_paint(const Ctx& c, const Plan::Face& face, const Surf& f, uint8_t what, int lu, int lv, int col, int a, int e, int row, int ch) {
    const Scale& S = c.S;
    const int cs = static_cast<int>(std::lround(c.plan.cell * c.T));
    const uint64_t id = c.b.seed;
    const bool first = col == a && lu == 0, last = col == e && lu == cs - 1;
    if (what == Plan::light) {
        // a light in a craft's grammar: a lit square in a dark frame
        const int b0 = S.pick(0, 1, 1);
        if (lu < b0 || lu > cs - 1 - b0 || lv < b0 || lv > ch - 1 - b0) return c.station ? skin_at(c, f) : paint_at(c.coat, c.metal, f, id, c.look);
        if (lu == b0 || lu == cs - 1 - b0 || lv == b0 || lv == ch - 1 - b0) return Paint{kSoot, 2};
        return Paint{c.plan.light_ink, glow(c.look, 7 + (lv == b0 + 1 ? 1 : 0))};
    }
    if (what == Plan::fan) {
        // a fan behind a grille across the run, its blades turned as far as the loop has turned it
        const double w = (e - a + 1) * cs, u = (col - a) * cs + lu + 0.5 - w / 2, v = lv + 0.5 - ch / 2.0, R = std::min(w, static_cast<double>(ch)) / 2;
        const double d2 = u * u + v * v;
        if (d2 > R * R) return c.station ? skin_at(c, f) : paint_at(c.coat, c.metal, f, id, c.look);
        if (d2 > (R - 1) * (R - 1)) return metal_at(c.metal, f, id, c.look, 1);
        const double spin = c.plan.turning ? static_cast<double>(c.look.frame) / kSmokeFrames : 0.0;
        const double a4 = (detmath::atan2_turns(u, v) + spin) * 4;
        return a4 - std::floor(a4) < 0.45 ? metal_at(c.metal, f, id, c.look, 0) : Paint{kSoot, 2};
    }
    if (c.station) {
        // the station: vents for louvres, a strip for rivets (lit along its middle where it crosses the middle, alone in
        // its row: a pair of lit strips would stare), readouts for meters (lit rectangles), access panels for hatches. Round
        // an upright drum a lit thing would show its row of cells bent into the front half of an ellipse, its two ends
        // higher than its middle, and the screen's rows would cut it into pairs of lit marks: there meters are panels
        // and strips are not lit (its core is a slot)
        const bool upright = c.plan.volumes[static_cast<std::size_t>(face.volume)].kind == Plan::upright;
        if (upright && what == Plan::meter) what = Plan::hatch;
        switch (what) {
            case Plan::louvres: {
                if (first || last || lv == 0 || lv == ch - 1) return Paint{c.trim, f.band - 1};
                const int slat = S.pick(2, 2, 3);
                return Paint{c.trim, floor_mod(lv - 1, slat) == slat - 1 ? f.band - 3 : f.band - (floor_mod(lv - 1, slat) == 0 ? 0 : 1)};
            }
            case Plan::rivets: {
                const int s0 = ch / 2 - S.pick(1, 1, 2) / 2, s1 = s0 + S.pick(1, 1, 2);
                if (lv >= s0 && lv < s1) {
                    // lit only where it is alone on the middle, and straight on the screen (not round an upright drum,
                    // where it would curve into a smile)
                    const Plan::Volume& v = c.plan.volumes[static_cast<std::size_t>(face.volume)];
                    const bool alone = a + e == face.cols - 1 && v.mirror == face.volume && v.kind != Plan::upright;
                    if (alone && e - a >= 2 && !first && !last) return Paint{c.light, glow(c.look, 7)};
                    return Paint{c.trim, f.band - 1};
                }
                if (lv == s0 - 1 || lv == s1) return Paint{c.trim, lv == s0 - 1 ? f.band - 2 : f.band + 1};
                return skin_at(c, f);
            }
            case Plan::meter: {
                // a readout: a dark glass in a frame, a bar lit across it to a length its cell gives
                const int b0 = S.pick(0, 0, 1), b1 = cs - 1 - b0, bv = ch - 1 - b0;
                if (lu < b0 || lu > b1 || lv < b0 || lv > bv) return skin_at(c, f);
                if (lu == b0 || lu == b1 || lv == b0 || lv == bv) return Paint{c.trim, lv == b0 ? 2 : 4};
                const int n = b1 - b0 - 1, nv = bv - b0 - 1, across = lu - b0 - 1, down = lv - b0 - 1;
                const int fill = 1 + static_cast<int>(hash3(id, col * 7 + row, 13) % static_cast<uint64_t>(std::max(1, n)));
                if (down == nv / 2 && across < fill) return Paint{c.light, glow(c.look, 8)};
                return Paint{c.light, glow(c.look, 4)};
            }
            case Plan::hatch: {
                const int x0 = col == a ? 1 : -1, x1 = col == e ? cs - 2 : cs;
                if (lv == 0 || lv == ch - 1 || (col == a && lu == 0) || (col == e && lu == cs - 1)) return Paint{c.trim, f.band - 1};
                if (lv == 1 || (col == a && lu == x0)) return Paint{c.plate, f.band + 1};
                if (lv == ch - 2 || (col == e && lu == x1)) return Paint{c.plate, f.band - 2};
                return skin_at(c, f, -1);
            }
            default:
                return skin_at(c, f);
        }
    }
    switch (what) {
        case Plan::louvres: {
            // slats across the run in a frame: the lit top of each, the dark gap under it
            if (first || last || lv == 0 || lv == ch - 1) return metal_at(c.metal, f, id, c.look, -1);
            const int slat = S.pick(2, 2, 3);
            return floor_mod(lv - 1, slat) == slat - 1 ? Paint{c.coat, f.band - 2} : Paint{c.coat, f.band + (floor_mod(lv - 1, slat) == 0 ? 1 : 0)};
        }
        case Plan::rivets: {
            // a strap of metal across the middle of the row, riveted at 24 and 32
            const int s0 = ch / 2 - S.pick(1, 1, 2) / 2, s1 = s0 + S.pick(1, 1, 2);
            if (lv >= s0 && lv < s1) {
                const bool rv = !S.small() && floor_mod(col * cs + lu, 3) == 1 && lv == s0;
                return metal_at(c.metal, f, id, c.look, rv ? 2 : (lv == s0 ? 1 : 0));
            }
            return paint_at(c.coat, c.metal, f, id, c.look);
        }
        case Plan::meter: {
            // a rectangle on the panel, one to a cell: a light face in a bezel of brass, its needle a stroke from the
            // middle to a lower corner. At 16 the face alone, three pixels by two: a mark in the middle of so small a
            // face would look back like the pupil of an eye
            if (S.small()) {
                if (lu <= 2 && lv >= 1 && lv <= 2) return Paint{kWhite, lv == 1 ? 7 : 6};
                return paint_at(c.coat, c.metal, f, id, c.look);
            }
            const int b0 = S.pick(0, 0, 1), b1 = cs - 1 - b0, bv = ch - 1 - b0;
            if (lu < b0 || lu > b1 || lv < b0 || lv > bv) return paint_at(c.coat, c.metal, f, id, c.look);
            if (lu == b0 || lu == b1 || lv == b0 || lv == bv) return metal_at(Metal::brass, f, id, c.look, lv == b0 ? 1 : 0);
            const int n = std::min(b1, bv) - b0 - 1, across = lu - b0 - 1, down = lv - b0 - 1;  // (the needle on a square of the face)
            const bool lean = hash3(id, col * 7 + row, 13) % 2 == 1;
            if (n >= 3 && down >= 1 && down < n && (lean ? across == n - 1 - down : across == down)) return Paint{kSoot, 2};
            return Paint{kWhite, down < (bv - b0 - 1) / 2 ? 7 : 6};
        }
        case Plan::hatch: {
            // a door over the run: lit along its top and west, a shadow along its foot and east, a handle
            const int x0 = col == a ? 1 : -1, x1 = col == e ? cs - 2 : cs;
            if (lv == 0 || lv == ch - 1 || (col == a && lu == 0) || (col == e && lu == cs - 1)) return Paint{c.coat, f.band};
            if (lv == 1 || (col == a && lu == x0)) return Paint{c.coat, f.band + 1};
            if (lv == ch - 2 || (col == e && lu == x1)) return Paint{c.coat, f.band - 2};
            if (col == e && lu == x1 - 1 && lv == ch / 2) return metal_at(c.metal, f, id, c.look, 2);
            return paint_at(c.coat, c.metal, f, id, c.look, -1);
        }
        default:
            return paint_at(c.coat, c.metal, f, id, c.look);
    }
}

// The core of a machine of the station at a point `f` of its face, `pu` across the face and `pv` down it (in pixels
// of the screen from the face's first column and row): a glass edge, and inside it the waves of the settled cyclic
// automaton, a cell of them a sixteenth of a tile, moved on a state a frame. `rows`: on a drum that lies, the rows of
// the screen where its rows of cells begin (see face_paint). Round an upright drum the rows of the face are the front
// halves of ellipses on the screen, the ends of a row higher than its middle: there the slot is lit only between the
// rows of the screen its top and its foot have on the front of the drum, so that it stands as an upright rectangle and
// its ends show no lit corners above its middle.
Paint core_paint(const Ctx& c, const Surf& f, double pu, double pv, const std::vector<int>* rows) {
    const double cs = c.plan.cell * c.T;
    const Plan::Face& face = c.plan.faces[static_cast<std::size_t>(c.plan.core_face)];
    const Plan::Volume& v = c.plan.volumes[static_cast<std::size_t>(face.volume)];
    const double u0 = c.plan.core_col * cs, u1 = (c.plan.core_col + c.plan.core_cols) * cs;
    double v0 = c.plan.core_row * cs, v1 = (c.plan.core_row + c.plan.core_rows) * cs;
    if (rows) {
        v0 = (*rows)[static_cast<std::size_t>(c.plan.core_row)] - rows->front();
        v1 = (*rows)[static_cast<std::size_t>(c.plan.core_row + c.plan.core_rows)] - rows->front();
    }
    const double edge = std::max(1.0, c.S.d(2.0));
    if (pu < u0 + edge || pu >= u1 - edge || pv < v0 + edge || pv >= v1 - edge) return Paint{c.trim, pv < v0 + edge ? 2 : 4};
    if (v.kind == Plan::upright) {
        // (the rows of the screen of the slot's top and foot on the front of the drum)
        const double front = (v.y0 + v.y1) / 2 * c.T + (v.x1 - v.x0) / 2 * c.T, top = face.v1 * c.T;
        const double row = c.V.row(f.p), first = c.V.row(V3{f.p.x, front, top - v0 - edge}), last = c.V.row(V3{f.p.x, front, top - v1 + edge});
        if (row < first || row >= last) return Paint{c.trim, 2};
    }
    const double per = c.T / 16.0;
    const int i = cell((pu - u0 - edge) / per), j = cell((pv - v0 - edge) / per);
    const int state = c.waves->get(i, j) + c.look.frame;
    return Paint{c.light, glow(c.look, core_tone(state))};
}

// The paint of a face of a volume at a point: its cell, or the plain panel round the cells. cu: across the face in
// tiles (the frame of face->u0); cv: down it in tiles from face->v1 (a box, an upright drum: a cell's rows are as many
// rows of the screen as it is wide). On a drum that lies, `rows` gives, for each row of cells and after the last, the row
// of the screen where it begins: its rows of cells are as high as the screen shows them (fewer rows near its top, which
// is seen from above, and more on its front), so that a line of a pixel in them is a row of the screen.
Paint face_paint(const Ctx& c, const Plan::Face* face, const Surf& f, double cu, double cv, const std::vector<int>* rows = nullptr) {
    if (!face) return skin_at(c, f);
    const int cs = static_cast<int>(std::lround(c.plan.cell * c.T));
    const double px_u = (cu - face->u0) * c.T;
    double px_v = cv * c.T;
    int row = 0, lv = 0, ch = cs;
    if (rows) {
        if (f.sy < rows->front() || f.sy >= rows->back()) return skin_at(c, f);
        row = static_cast<int>(std::upper_bound(rows->begin(), rows->end(), f.sy) - rows->begin()) - 1;
        lv = f.sy - (*rows)[static_cast<std::size_t>(row)];
        ch = (*rows)[static_cast<std::size_t>(row + 1)] - (*rows)[static_cast<std::size_t>(row)];
        px_v = f.sy - rows->front() + 0.5;
        if (ch < 1) return skin_at(c, f);
    } else {
        row = cell(px_v / cs);
        lv = std::clamp(cell(px_v) - row * cs, 0, cs - 1);
    }
    if (px_u < 0 || px_v < 0) return skin_at(c, f);
    const int col = cell(px_u / cs);
    if (col >= face->cols || row >= face->rows) return skin_at(c, f);
    const uint8_t what = face->at(row, col);
    if (what == Plan::core) return core_paint(c, f, px_u, px_v, rows);
    if (what == Plan::panel || what == Plan::valve || what == Plan::pipe) return skin_at(c, f);
    int a = col, e = col;
    while (a > 0 && face->at(row, a - 1) == what) --a;
    while (e + 1 < face->cols && face->at(row, e + 1) == what) ++e;
    const int lu = std::clamp(cell(px_u) - col * cs, 0, cs - 1);
    return cell_paint(c, *face, f, what, lu, lv, col, a, e, row, ch);
}

// The hand wheel of the valve: its middle and its radius, in pixels. It stands out of its cell toward the viewer and
// is raised as many rows of the screen as that brings it down (in the view V: half as far as it stands out), so that on
// the screen its middle is the middle of its cell. Moved toward the viewer alone, it would show low, over the row under
// it: of a bank of three meters there, the two left at its sides would stare out on either side of it. Drawn and told
// (machine_rounds()) from here.
struct ValveWheel {
    V3 middle;
    double R = 0;
};

ValveWheel valve_wheel(const Scale& S, const Plan& plan, const Projection& V) {
    const double T = S.T;
    const Plan::Face& f = plan.faces[static_cast<std::size_t>(plan.valve_face)];
    const Plan::Volume& v = plan.volumes[static_cast<std::size_t>(f.volume)];
    ValveWheel w;
    w.R = std::max(2.0, plan.cell * T * 0.62);
    w.middle.x = (v.x0 + v.x1) / 2 * T;
    if (v.kind == Plan::lying) {
        // on the curve of the drum, at the middle of its cell along the arc from the top
        const double r = (v.z1 - v.z0) / 2 * T, arc = (f.v0 + (plan.valve_row + 0.5) * plan.cell) * T, out = S.d(2.0);
        double s = 0, co = 1;
        detmath::sincos_sym(arc / r / detmath::kTau, s, co);
        w.middle.y = (v.y0 + v.y1) / 2 * T + r * s + out;
        w.middle.z = (v.z0 * T + r) + r * co + V.height_of_rows(V.rows_back(out));
    } else {
        // on the south face of a box, or the front of an upright drum
        const double out = S.d(2.5);
        w.middle.y = (v.kind == Plan::upright ? (v.y0 + v.y1) / 2 * T + (v.x1 - v.x0) / 2 * T : v.y1 * T) + out;
        w.middle.z = (f.v1 - (plan.valve_row + 0.5) * plan.cell) * T + V.height_of_rows(V.rows_back(out));
    }
    return w;
}

// A pipe up a face, from the top of its cells at row r of column col down to the foot of its volume, where it goes into
// the floor: its axis on the ground, its radius, its foot and its top, in pixels.
struct PipeUp {
    double x = 0, y = 0, r = 0, zb = 0, zt = 0;
};

PipeUp pipe_up(const Scale& S, const Plan& plan, const Plan::Face& f, int col, int r) {
    const double T = S.T, cs = plan.cell * T;
    const Plan::Volume& v = plan.volumes[static_cast<std::size_t>(f.volume)];
    PipeUp u;
    u.zt = (f.v1 - r * plan.cell) * T - S.d(1.0), u.zb = v.z0 * T;
    u.r = std::max(0.75, cs * 0.22);
    if (v.kind == Plan::box) {
        u.x = (f.u0 + (col + 0.5) * plan.cell) * T;
        u.y = v.y1 * T + u.r + 0.5;
    } else {
        const double R = (v.x1 - v.x0) / 2 * T, a = (f.u0 + (col + 0.5) * plan.cell) * T / R;
        double s = 0, co = 1;
        detmath::sincos_sym(a / detmath::kTau, s, co);
        u.x = (v.x0 + v.x1) / 2 * T + (R + u.r + 0.5) * s;
        u.y = (v.y0 + v.y1) / 2 * T + (R + u.r + 0.5) * co;
    }
    return u;
}

void draw_machine_impl(const Scale& S, Pic& p, const Building& b, const Look& look, const MachineStyle* style) {
    const Plan plan = plan_machine(b, style);
    const Metal metal = static_cast<Metal>(std::clamp(b.wall, 0, 2));
    const Grid waves = plan.station || plan.core_face >= 0 ? core_waves(b.seed) : Grid(16, 8);
    Ctx c{S, plan, b, look, metal, coat_of(b.paint), static_cast<double>(S.T), object_view(S, b)};
    Solids so(p, c.V);
    const Projection& V = c.V;
    if (plan.station) {
        c.station = true;
        c.plate = b.wall == 1 ? static_cast<uint8_t>(kHullDark) : static_cast<uint8_t>(kHull);
        c.trim = b.wall == 1 ? static_cast<uint8_t>(kHull) : static_cast<uint8_t>(kHullDark);
        static const uint8_t kLights[4] = {kLime, kCyan, kCrimson, kAmber};
        c.light = kLights[std::clamp(b.paint, 0, 3)];
        c.waves = &waves;
    }
    if (plan.styled) {
        // (a craft's grammar: its lights, and its core, in the craft's light)
        c.light = plan.light_ink;
        if (plan.core_face >= 0) c.waves = &waves;
    }
    const bool station = plan.station;
    const double T = S.T;
    const uint64_t id = b.seed;
    const auto bare = [=, &c](const Surf& f) { return trim_at(c, f); };
    // what stands under the rest: iron (the works), dark plating (the station)
    const auto base_at = [=](const Surf& f, int extra) -> Paint {
        if (station) return Paint{kHullDark, f.band + extra};
        return metal_at(Metal::iron, f, id, look, extra);
    };
    const auto face_of = [&](int volume) -> const Plan::Face* {
        for (const Plan::Face& f : plan.faces)
            if (f.volume == volume) return &f;
        return nullptr;
    };
    for (std::size_t k = 0; k < plan.volumes.size(); ++k) {
        const Plan::Volume& v = plan.volumes[k];
        const Plan::Face* face = face_of(static_cast<int>(k));
        const double x0 = v.x0 * T, x1 = v.x1 * T, y0 = v.y0 * T, y1 = v.y1 * T, z0 = v.z0 * T, z1 = v.z1 * T;
        const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        switch (v.kind) {
            case Plan::box: {
                if (v.role == Plan::plinth) {
                    const int stripe = S.pick(4, 4, 6);
                    so.box(V3{x0, y0, z0}, V3{x1, y1, z1}, [=](const Surf& f) -> Paint {
                        if (f.face == Face::top && look.snowy) return Paint{kSnow, 7};
                        if (f.face != Face::top && grimy(S, f.v, f.u, id, look)) return Paint{kGrime, 4};
                        // the plinth of a station: hazard stripes along its front
                        if (station && f.face != Face::top) return floor_mod(cell(f.p.x) + cell(f.p.z), stripe) < stripe / 2 ? Paint{kHazard, f.band + 1} : Paint{kHullDark, 2};
                        return base_at(f, f.face == Face::top ? -2 : -1);
                    });
                    break;
                }
                const bool open_top = v.role == Plan::body && !(plan.volumes.size() > 1 && [&] {
                    for (const Plan::Volume& t : plan.volumes)
                        if (t.role == Plan::top || t.role == Plan::housing) return true;
                    return false;
                }());
                const int top_detail = static_cast<int>(hash3(id, 31, 7) % 3);  // a grille, a hatch, or plain plates
                so.box(V3{x0, y0, z0}, V3{x1, y1, z1}, [=, &c](const Surf& f) -> Paint {
                    if (f.face == Face::top) {
                        // (a line of a pixel across the top is a row of the screen: a run of the ground of row)
                        const double row = V.run_of_rows(1.0);
                        if (look.snowy) return Paint{kSnow, f.v < row ? 8 : 7};
                        // a lip of metal round the top
                        if (f.u < 1 || f.v < row || f.u >= x1 - x0 - 1 || f.v >= y1 - y0 - row) return trim_at(c, f);
                        if (open_top && x1 - x0 >= S.d(40.0) && V.rows_back(y1 - y0) >= S.d(16.0)) {
                            // on the middle of a large top: a grille of louvres or a hatch, its own mirror image; its slats
                            // across it in rows of the screen
                            const double du = std::fabs(f.u - (x1 - x0) / 2), dv = f.v - (y1 - y0) / 2;
                            const double hw = std::floor((x1 - x0) * 0.2), hd = std::floor((y1 - y0) * 0.22);
                            if (top_detail < 2 && du < hw && std::fabs(dv) < hd) {
                                const bool edge = du >= hw - 1 || std::fabs(dv) >= hd - row;
                                if (edge) return trim_at(c, f, dv < 0 ? 0 : -2);
                                if (top_detail == 0) {
                                    const bool gap = floor_mod(cell(V.rows_back(f.v)), S.pick(2, 2, 3)) == 0;
                                    if (station) return Paint{c.trim, gap ? f.band - 3 : f.band - 1};
                                    return Paint{c.coat, gap ? f.band - 3 : f.band - 1};
                                }
                                return skin_at(c, f, 0);
                            }
                        }
                        return skin_at(c, f, -1);
                    }
                    if (f.p.z - z0 < 1) return trim_at(c, f, -1);
                    const Paint on = face_paint(c, face, f, f.p.x / T, face ? (face->v1 * T - f.p.z) / T : 0.0);
                    if (station && on.ramp == c.light) return on;  // grime does not cover what glows
                    if (grimy(S, f.p.z, f.p.x, id, look)) return Paint{kGrime, 4};
                    return on;
                });
                break;
            }
            case Plan::upright: {
                so.cylinder(V3{cx, cy, z0}, (x1 - x0) / 2, z1 - z0, [=, &c](const Surf& f) -> Paint {
                    if (f.face == Face::top) {
                        if (look.snowy) return Paint{kSnow, 7};
                        // a plain top: a lit rim, nothing in its middle
                        if (on_rim(V, f.u, f.v, (x1 - x0) / 2, 1.0)) return trim_at(c, f, 1);
                        return skin_at(c, f, -1, false);
                    }
                    if (f.v < 1) return trim_at(c, f, -1);
                    // its front, along the arc
                    const double r = (x1 - x0) / 2;
                    const bool front = face && std::fabs(f.u) <= r * 0.96 + 0.5;
                    const Paint on = front ? face_paint(c, face, f, f.u / T, (face->v1 * T - f.p.z) / T) : skin_at(c, f);
                    if (station && on.ramp == c.light) return on;  // grime does not cover what glows
                    if (grimy(S, f.v, f.u, id, look)) return Paint{kGrime, 4};
                    return on;
                });
                break;
            }
            case Plan::lying: {
                // the drum on two saddles, mirror images of each other
                const double r = (z1 - z0) / 2, axis = z0 + r;
                for (const double side : {-1.0, 1.0}) {
                    const double sx = cx + side * (x1 - x0) * 0.3, sw = std::max(2.0, S.d(3.0));
                    so.box(V3{sx - sw, cy - r * 0.75, plan.volumes.back().role == Plan::plinth ? plan.volumes.back().z1 * T : 0.0}, V3{sx + sw, cy + r * 0.75, axis - r * 0.5},
                           [=](const Surf& f) -> Paint {
                               if (f.face == Face::top && look.snowy) return Paint{kSnow, 7};
                               return base_at(f, -1);
                           });
                }
                // its rows of cells as the screen shows them: the row of the screen where each begins down the arc from its
                // top (the same all along it), and the row of its top line; its plates are laid in rows of the screen down
                // from that line, so that their seams are rows of the screen where its top is foreshortened
                std::vector<int> rows;
                if (face)
                    for (int k = 0; k <= face->rows; ++k) {
                        double sn = 0, co = 1;
                        detmath::sincos_sym((face->v0 + k * plan.cell) * T / r / detmath::kTau, sn, co);
                        rows.push_back(static_cast<int>(std::lround(V.row(V3{0, cy + r * sn, axis + r * co}))));
                    }
                const int top_row = static_cast<int>(std::lround(V.row(V3{0, cy, axis + r})));
                so.lying(V3{x0, cy, axis}, V3{x1, cy, axis}, r, [=, &c](const Surf& s) -> Paint {
                    if (look.snowy && s.n.z > 0.72) return Paint{kSnow, s.n.z > 0.9 ? 8 : 7};
                    Surf f = on_drum(s);
                    f.v = f.sy - top_row;
                    // its ends: a ring of metal at each
                    if (f.p.x - x0 < S.d(2.0) || x1 - f.p.x < S.d(2.0)) return trim_at(c, f, f.p.x - x0 < S.d(2.0) ? 0 : 1);
                    if (face) return face_paint(c, face, f, f.p.x / T, 0.0, &rows);
                    return skin_at(c, f);
                });
                break;
            }
            case Plan::dome:
                so.dome(V3{cx, cy, z0}, (x1 - x0) / 2, z1 - z0, [=, &c](const Surf& f) -> Paint {
                    if (look.snowy && f.band >= 6) return Paint{kSnow, f.band >= 7 ? 8 : 7};
                    return station ? skin_at(c, f, 0, false) : trim_at(c, f);
                });
                break;
            case Plan::cone:
                so.cone(V3{cx, cy, z0}, (x1 - x0) / 2, z1 - z0, [=, &c](const Surf& f) -> Paint {
                    if (look.snowy && f.band >= 6) return Paint{kSnow, f.band >= 7 ? 8 : 7};
                    return trim_at(c, f);
                });
                break;
            case Plan::hopper: {
                // a funnel, wide at its mouth: its rim lit, its inside dark; it stands on its narrow end
                const double R = (x1 - x0) / 2, h = z1 - z0, narrow = R * 0.35;
                so.revolve(V3{cx, cy, z0}, h, [=](double s) { return narrow + (R - narrow) * (s / h); }, [=, &c](const Surf& f) -> Paint {
                    if (f.face == Face::top) {
                        // its rim, lit; inside, filled to the brim with grain, heaped a little in the middle (not a dark
                        // mouth: a big dark disc would stare)
                        const double d = std::sqrt(f.u * f.u + f.v * f.v);
                        if (on_rim(V, f.u, f.v, R, S.pick(1.0, 1.0, 1.5))) return trim_at(c, f, 1);
                        if (look.snowy) return Paint{kSnow, 7};
                        const int speck = hash3(id ^ 0x67a1ull, cell(f.u) + 512, cell(f.v) + 512) % 5 == 0 ? -1 : 0;
                        return Paint{kSack, (d < R * 0.45 ? 6 : 5) + (S.small() ? 0 : speck) - (f.u + f.v > R * 0.5 ? 1 : 0)};
                    }
                    return trim_at(c, f);
                });
                break;
            }
            case Plan::dish: {
                // a dish on a short mount, its face tilted toward the south: hollow, lit away from the light, its rim lit
                const double R = (x1 - x0) / 2, depth = std::max(1.0, S.d(2.0));
                const V3 back{cx, cy, z0 + R * 0.75}, face{cx, cy + depth * 0.7, z0 + R * 0.75 + depth * 0.7};
                so.cylinder(V3{cx, cy, z0}, std::max(1.0, R * 0.16), R * 0.75, bare);
                so.rod(back, face, R, [=, &c](const Surf& f) -> Paint {
                    if (f.face != Face::south) return trim_at(c, f);
                    const double d = std::sqrt(f.u * f.u + f.v * f.v);
                    if (d >= R - 1) return trim_at(c, f, 1);
                    Paint q = station ? skin_at(c, f, 0, false) : paint_at(c.coat, c.metal, f, id, look);
                    q.tone += (f.u - f.v) / std::max(1.0, R) > 0.1 ? 1 : ((f.u - f.v) / std::max(1.0, R) < -0.3 ? -1 : 0);
                    return q;
                });
                const V3 tip{face.x, face.y + R * 0.55, face.z + R * 0.55};
                so.rod(face, tip, std::max(0.55, R * 0.08), bare);
                break;
            }
            case Plan::wheel: {
                // a wheel that stands on top facing the south; it turns if the craft's machines turn
                const double R = (x1 - x0) / 2, t = std::max(1.0, S.d(2.0));
                const double turn = plan.turning ? static_cast<double>(look.frame) / kSmokeFrames : 0.0;
                so.box(V3{cx - std::max(1.0, S.d(1.5)), cy - t, z0}, V3{cx + std::max(1.0, S.d(1.5)), cy + t, z0 + R}, bare);
                spoked_wheel(so, V3{cx, cy + t + 1, z0 + R}, R, t, 6, turn / 6.0 * 6.0, S.pick(1.0, 1.0, 1.5), S.pick(1.0, 1.0, 1.2), [=, &c](const Surf& f) { return trim_at(c, f, 1); });
                break;
            }
            case Plan::stack: {
                // a lean pipe stack with a cap: its top plain
                const double r = (x1 - x0) / 2, cap = std::max(1.0, S.d(2.0));
                so.cylinder(V3{cx, cy, z0}, r, z1 - z0 - cap, bare);
                so.cylinder(V3{cx, cy, z1 - cap}, r + S.pick(0.5, 0.75, 1.0), cap, [=, &c](const Surf& f) -> Paint {
                    if (f.face == Face::top && look.snowy) return Paint{kSnow, 7};
                    return trim_at(c, f, f.face == Face::top ? 0 : 1);
                });
                break;
            }
        }
    }
    // ---- the pipes of the cells: up the faces where a column holds pipes, and across to the sides (cables, dark, on a
    // machine of the station)
    const auto pipe_skin = [=, &c](const Surf& s, bool lying) -> Paint {
        if (look.snowy && (lying ? s.n.z > 0.72 : s.face == Face::top)) return Paint{kSnow, 7};
        if (station) return Paint{kHullDark, (lying ? on_drum(s).band : s.band) - 1};
        return metal_at(c.metal, lying ? on_drum(s) : s, id, look);
    };
    for (const Plan::Face& f : plan.faces) {
        const Plan::Volume& v = plan.volumes[static_cast<std::size_t>(f.volume)];
        if (v.kind == Plan::lying) continue;
        for (int col = 0; col < f.cols; ++col)
            for (int r = 0; r < f.rows;) {
                if (f.at(r, col) != Plan::pipe) {
                    ++r;
                    continue;
                }
                int e = r;
                while (e + 1 < f.rows && f.at(e + 1, col) == Plan::pipe) ++e;
                const bool joins = f.volume == 0 && (col == 0 || col == f.cols - 1) && [&] {
                    for (const Plan::Pipe& q : plan.pipes)
                        for (int k = r; k <= e; ++k)
                            if (std::fabs(q.z - (f.v1 - (k + 0.5) * plan.cell)) < 1e-9) return true;
                    return false;
                }();
                if (!joins) {
                    const PipeUp u = pipe_up(S, plan, f, col, r);
                    so.cylinder(V3{u.x, u.y, u.zb}, u.r, u.zt - u.zb, [=](const Surf& s) -> Paint { return pipe_skin(s, false); });
                }
                r = e + 1;
            }
    }
    for (const Plan::Pipe& q : plan.pipes)
        so.lying(V3{q.x0 * T, q.y * T, q.z * T}, V3{q.x1 * T, q.y * T, q.z * T}, std::max(0.75, q.r * T), [=](const Surf& f) -> Paint { return pipe_skin(f, true); });
    // ---- the valve: a hand wheel of four spokes on a stem (see valve_wheel), the stem hidden behind its upper spoke
    if (plan.valve_face >= 0) {
        const ValveWheel w = valve_wheel(S, plan, V);
        const V3 m = w.middle;
        so.lying(V3{m.x, m.y - S.d(3.5), m.z}, V3{m.x, m.y - S.d(1.0), m.z}, S.pick(0.8, 1.0, 1.2), bare);
        spoked_wheel(so, m, w.R, S.d(1.2), 4, 0.0, S.pick(1.0, 1.0, 1.3), S.pick(1.0, 1.0, 1.2), [=](const Surf& f) {
            return metal_at(metal == Metal::iron ? Metal::brass : metal, f, id, look, 1);
        });
    }
    const int ext = inlets(S, so, b, look);
    finish(so, 0, ext);
}

void draw_machine(const Scale& S, Pic& p, const Building& b, const Look& look) { draw_machine_impl(S, p, b, look, nullptr); }

int machine_height(const Scale& S, const Building& b) {
    const Plan plan = plan_machine(b);
    double top = 0;
    for (const Plan::Volume& v : plan.volumes) top = std::max(top, v.z1);
    return static_cast<int>(std::ceil(top * S.T)) + S.px(4);
}

std::vector<Round> machine_rounds(const Scale& S, const Building& b, int) {
    const Plan plan = plan_machine(b);
    const Projection V = object_view(S, b);
    const double T = S.T;
    std::vector<Round> out;
    for (const Plan::Volume& v : plan.volumes) {
        // the tops of drums, stacks, domes and cones: level circles, ellipses on the screen
        const double cx = (v.x0 + v.x1) / 2 * T, cy = (v.y0 + v.y1) / 2 * T, r = (v.x1 - v.x0) / 2 * T;
        Round t;
        t.what = Round::top;
        t.x = cx, t.r = r, t.ry = V.rows_back(r), t.y = V.row(V3{cx, cy, v.z1 * T});
        if (v.kind == Plan::upright || v.kind == Plan::stack || v.kind == Plan::dome || v.kind == Plan::cone) out.push_back(t);
        if (v.kind == Plan::hopper) {
            t.plain = false;  // its dark mouth: it stands on the middle, alone
            out.push_back(t);
        }
    }
    // the tops of the pipes up the faces: plain, in pairs
    for (const Plan::Face& f : plan.faces) {
        if (plan.volumes[static_cast<std::size_t>(f.volume)].kind == Plan::lying) continue;
        for (int col = 0; col < f.cols; ++col)
            for (int r = 0; r < f.rows; ++r)
                if (f.at(r, col) == Plan::pipe && (r == 0 || f.at(r - 1, col) != Plan::pipe)) {
                    const PipeUp u = pipe_up(S, plan, f, col, r);
                    Round t;
                    t.what = Round::top;
                    t.x = u.x, t.y = V.row(V3{u.x, u.y, u.zt}), t.r = u.r, t.ry = V.rows_back(u.r), t.plain = true;
                    out.push_back(t);
                }
    }
    if (plan.valve_face >= 0) {
        // the hand wheel, facing the south: a circle
        const ValveWheel v = valve_wheel(S, plan, V);
        Round w;
        w.what = Round::wheel;
        w.spokes = 4, w.turn = 0, w.rim = S.pick(1.0, 1.0, 1.3), w.plain = false;
        w.r = w.ry = v.R;
        w.x = v.middle.x, w.y = V.row(v.middle);
        out.push_back(w);
    }
    return out;
}

// A machine of the station moves: its core glows in the loop. One of the works does not.
bool machine_moves(const Building& b, const Look&) { return plan_machine(b).core_face >= 0; }

}  // namespace

void draw_machine_styled(const Scale& S, Pic& p, const Building& b, const Look& look, const MachineStyle& style) { draw_machine_impl(S, p, b, look, &style); }

int machine_height_styled(const Scale& S, const Building& b, const MachineStyle& style) {
    const Plan plan = plan_machine(b, &style);
    double top = 0;
    for (const Plan::Volume& v : plan.volumes) top = std::max(top, v.z1);
    return static_cast<int>(std::ceil(top * S.T)) + S.px(4);
}

bool machine_moves_styled(const Building& b, const MachineStyle& style) {
    const Plan plan = plan_machine(b, &style);
    return plan.core_face >= 0 || plan.turning;
}

const ObjectDef& machine_def() {
    static const ObjectDef def = {
        {"machine", 2, 1, 1, 1, 4, 2, 128, "a machine generated whole: a body and up to two more volumes, mirrored, its faces cut into cells by rule 90 or 150"},
        {{{"body", {"box", "upright", "lying"}}, &Building::shape},
         {{"metal", {"iron", "copper", "brass"}}, &Building::wall},
         {{"paint", {"green", "blue", "red", "ochre"}}, &Building::paint},
         {{"make", {"works", "station"}}, &Building::roof}},
        settle_machine,
        draw_machine,
        machine_height,
        machine_moves,
        machine_rounds,
        nullptr,
    };
    return def;
}

}  // namespace spritegen::tiles::building_detail
