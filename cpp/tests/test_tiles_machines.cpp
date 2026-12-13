// Tile generator checks for generated machines and round things (see objects.hpp):
//  * objects_symmetry: over many seeds and every size, a generated machine is its own mirror image about the line
//    from north to south through its middle: every volume stands on that line or has its mirror image across it,
//    every face that shows is cut into cells whose rows are their own mirror images (rule 90 or 150 run from a start
//    that is its own mirror image), a face beside the middle holds the mirror image of the cells of its partner,
//    the pipes between volumes come in mirrored pairs, a valve lies in the middle column of a face on the middle,
//    its wheel shown on the middle of its cell and hardly wider than it, at every size;
//    drawn at 16 pixels (where nothing is smoothed), what it draws solid is its own mirror image, pixel for pixel;
//    and the machines of different seeds differ
//  * objects_motifs: over many seeds, no kind of object shows a mirrored pair of round things (wheels, valves,
//    lamps, hatches, the ends of drums, tops with a mark in their middle) side by side: two such at one height are
//    a row of three or more; a pair of upright drums side by side has plain tops; the valves and wheels of every
//    kind have spokes and no hub: drawn, the pixel in a wheel's middle has the colour of its spokes, which reach out
//    from it, not a colour of its own
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "../src/tiles/objects_internal.hpp"
#include "check.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using building_detail::MachinePlan;
using building_detail::Round;

namespace {

Building a_machine(int w, int h, uint64_t seed) {
    Building b;
    b.kind = "machine";
    b.w = w, b.h = h;
    b.seed = seed;
    return b;
}

// The sizes a machine may have.
std::vector<std::pair<int, int>> machine_sizes() {
    std::vector<std::pair<int, int>> out;
    const ObjectKind& k = *find_object_kind("machine");
    for (int w = k.min_w; w <= k.max_w; ++w)
        for (int h = k.min_h; h <= k.max_h; ++h) out.push_back({w, h});
    return out;
}

bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

int alpha(uint32_t c) { return static_cast<int>(c >> 24); }

}  // namespace

TEST_SUITE(objects_symmetry) {
    int machines = 0, broken = 0, faces = 0, valves = 0, volumes = 0;
    std::set<uint64_t> looks;
    for (const auto& [w, h] : machine_sizes())
        for (uint64_t seed = 1; seed <= 36; ++seed) {
            const Building s = settled_object(a_machine(w, h, seed * 7919 + static_cast<uint64_t>(w * 10 + h)), 1);
            const MachinePlan p = building_detail::plan_machine(s);
            const double mid = s.w / 2.0;
            std::string why;
            // the volumes: on the middle, or mirrored
            for (std::size_t k = 0; k < p.volumes.size(); ++k) {
                const MachinePlan::Volume& v = p.volumes[k];
                ++volumes;
                if (v.mirror < 0 || v.mirror >= static_cast<int>(p.volumes.size())) {
                    why += "a volume without a mirror; ";
                    continue;
                }
                const MachinePlan::Volume& m = p.volumes[static_cast<std::size_t>(v.mirror)];
                const bool mirrored = near(v.x0 + m.x1, 2 * mid) && near(v.x1 + m.x0, 2 * mid) && near(v.y0, m.y0) && near(v.y1, m.y1) && near(v.z0, m.z0) &&
                                      near(v.z1, m.z1) && v.kind == m.kind && m.mirror == static_cast<int>(k);
                if (!mirrored) why += "volume " + std::to_string(k) + " is not its mirror's image; ";
                // (its ground in metres: from y = -h at its back edge to y = h at its front edge, a tile two metres back)
                if (v.x0 < -1e-9 || v.x1 > s.w + 1e-9 || v.y0 < -s.h - 1e-9 || v.y1 > s.h + 1e-9) why += "a volume beyond the rectangle; ";
            }
            // the faces: every row its own mirror image; a face beside the middle the image of its partner
            for (std::size_t f = 0; f < p.faces.size(); ++f) {
                const MachinePlan::Face& face = p.faces[f];
                ++faces;
                for (int r = 0; r < face.rows; ++r)
                    for (int c = 0; c < face.cols; ++c)
                        if (face.at(r, c) != face.at(r, face.cols - 1 - c)) why += "a row of a face is not its own mirror image; ";
                if (face.mirror < 0 || face.mirror >= static_cast<int>(p.faces.size())) {
                    why += "a face without a mirror; ";
                    continue;
                }
                const MachinePlan::Face& other = p.faces[static_cast<std::size_t>(face.mirror)];
                if (other.cols != face.cols || other.rows != face.rows) {
                    why += "a face and its mirror differ in size; ";
                    continue;
                }
                for (int r = 0; r < face.rows; ++r)
                    for (int c = 0; c < face.cols; ++c)
                        if (face.at(r, c) != other.at(r, other.cols - 1 - c)) why += "a face is not the image of its mirror; ";
                const MachinePlan::Volume& v = p.volumes[static_cast<std::size_t>(face.volume)];
                if (v.kind == MachinePlan::box && !(near(face.u0 + other.u1, 2 * mid) && near(face.u1 + other.u0, 2 * mid))) why += "the cells of a face are not mirrored; ";
            }
            // the pipes between volumes: in mirrored pairs
            for (std::size_t k = 0; k < p.pipes.size(); ++k) {
                const MachinePlan::Pipe& q = p.pipes[k];
                if (q.mirror < 0 || q.mirror >= static_cast<int>(p.pipes.size())) {
                    why += "a pipe without a mirror; ";
                    continue;
                }
                const MachinePlan::Pipe& m = p.pipes[static_cast<std::size_t>(q.mirror)];
                if (!(near(q.x0 + m.x1, 2 * mid) && near(q.x1 + m.x0, 2 * mid) && near(q.z, m.z) && near(q.y, m.y))) why += "a pipe is not its mirror's image; ";
            }
            // the valve: in the middle column of a face that stands on the middle
            if (p.valve_face >= 0) {
                ++valves;
                const MachinePlan::Face& face = p.faces[static_cast<std::size_t>(p.valve_face)];
                const MachinePlan::Volume& v = p.volumes[static_cast<std::size_t>(face.volume)];
                if (face.cols % 2 == 0 || p.valve_col != face.cols / 2 || v.mirror != face.volume || face.at(p.valve_row, p.valve_col) != MachinePlan::valve)
                    why += "the valve is not in the middle column of a face on the middle; ";
                // its wheel shows on the middle of its cell, and is hardly wider than the cell: it hides nothing of the
                // rows above and under it (over the middle of a bank of three meters, it would leave two staring at its
                // sides). The middle of the cell on the screen, from the plan: where the view of the object shows the
                // middle of the cell on its face
                for (const int T : tile_sizes()) {
                    const double cell = building_detail::kMachineCell * T;
                    const building_detail::Projection V = building_detail::object_view(building_detail::scale_of(T), s);
                    double sy = 0;
                    if (v.kind == MachinePlan::lying) {
                        const double r = (v.z1 - v.z0) / 2 * T, arc = (face.v0 + (p.valve_row + 0.5) * building_detail::kMachineCell) * T;
                        double sn = 0, cs = 1;
                        detmath::sincos_sym(arc / r / detmath::kTau, sn, cs);
                        sy = V.row(building_detail::V3{0, (v.y0 + v.y1) / 2 * T + r * sn, v.z0 * T + r + r * cs});
                    } else {
                        const double front = v.kind == MachinePlan::upright ? ((v.y0 + v.y1) / 2 + (v.x1 - v.x0) / 2) * T : v.y1 * T;
                        sy = V.row(building_detail::V3{0, front, (face.v1 - (p.valve_row + 0.5) * building_detail::kMachineCell) * T});
                    }
                    int wheels = 0;
                    for (const Round& r : building_detail::round_things(building_detail::scale_of(T), s, 0)) {
                        if (r.what != Round::wheel) continue;
                        ++wheels;
                        if (std::fabs(r.y - sy) > 0.5 || std::fabs(r.x - (v.x0 + v.x1) / 2 * T) > 0.5 || r.r > 0.65 * cell)
                            why += "at " + std::to_string(T) + " the wheel of the valve shows at " + std::to_string(r.y) + ", radius " + std::to_string(r.r) +
                                   ", its cell at " + std::to_string(sy) + "; ";
                    }
                    if (wheels != 1) why += "a valve drawn as " + std::to_string(wheels) + " wheels; ";
                }
            }
            // drawn at 16 (crisp): what is solid is its own mirror image
            const Image img = draw_object(s, Tint{0, 3, 0}, 1, 1, 0, 16);
            const int M = object_reach("machine", 16), W = s.w * 16;
            int odd = 0;
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < W; ++x) odd += (alpha(img.get(M + x, y)) == 255) != (alpha(img.get(M + W - 1 - x, y)) == 255);
            if (odd) why += std::to_string(odd) + " solid pixels without their mirror image at 16; ";
            looks.insert(image_hash(img));
            ++machines;
            if (!why.empty() && ++broken <= 10) CHECK(false, "the machine of seed %d, %d x %d (body %d): %s", static_cast<int>(s.seed % 100000), w, h, s.shape, why.c_str());
        }
    CHECK(broken == 0 && valves > 20 && faces > machines, "%d machines (%d volumes, %d faces, %d valves), %d of them not their own mirror image or with a valve off its cell", machines, volumes,
          faces, valves, broken);
    CHECK(looks.size() == static_cast<std::size_t>(machines), "of %d machines of different seeds %zu look different", machines, looks.size());
}

TEST_SUITE(objects_motifs) {
    // the kinds of round thing that would look back as one of a pair of eyes (a plain top or end may stand in a pair)
    const auto eye = [](const Round& r) { return r.what == Round::wheel || r.what == Round::lamp || r.what == Round::hatch || !r.plain; };
    int objects = 0, pairs = 0, wheels = 0, hubs = 0, side_tops = 0;
    for (const ObjectKind& k : object_kinds())
        for (uint64_t seed = 1; seed <= (std::string(k.name) == "machine" ? 160u : 24u); ++seed) {
            Building b;
            b.kind = k.name;
            b.w = k.min_w + static_cast<int>(seed % static_cast<uint64_t>(k.max_w - k.min_w + 1));
            b.h = k.min_h + static_cast<int>((seed / 3) % static_cast<uint64_t>(k.max_h - k.min_h + 1));
            b.seed = seed * 104729 + 17;
            const Building s = settled_object(b, 1);
            for (const int T : tile_sizes()) {
                const Scale S = building_detail::scale_of(T);
                for (const int frame : {0, 3}) {
                    const std::vector<Round> rounds = building_detail::round_things(S, s, frame);
                    ++objects;
                    // no two that would stare side by side at one height, but in a row of three or more
                    for (std::size_t a = 0; a < rounds.size(); ++a) {
                        if (!eye(rounds[a])) continue;
                        int in_row = 0;
                        bool beside = false;
                        // (at one height: their middles within half the height of the taller on the screen; a level circle
                        // shows half as high as it is wide)
                        for (std::size_t c = 0; c < rounds.size(); ++c) {
                            if (!eye(rounds[c]) || std::fabs(rounds[c].y - rounds[a].y) > std::max(1.0, 0.5 * std::max(rounds[a].ry, rounds[c].ry))) continue;
                            ++in_row;
                            beside = beside || (c != a && std::fabs(rounds[c].x - rounds[a].x) < 8 * std::max(rounds[a].r, rounds[c].r));
                        }
                        if (beside && in_row < 3 && ++pairs <= 8)
                            CHECK(false, "a %s (seed %d) at %d: a pair of round things side by side at %.1f, %.1f", k.name, static_cast<int>(seed), T, rounds[a].x, rounds[a].y);
                    }
                    // a pair of upright drums side by side: plain tops
                    if (std::string(k.name) == "machine" && frame == 0 && T == 32) {
                        const MachinePlan p = building_detail::plan_machine(s);
                        for (const MachinePlan::Volume& v : p.volumes)
                            if (v.role == MachinePlan::side && v.kind == MachinePlan::upright) {
                                ++side_tops;
                                for (const Round& r : rounds)
                                    if (r.what == Round::top && std::fabs(r.x - (v.x0 + v.x1) / 2 * T) < 0.5 && !r.plain && ++pairs <= 8)
                                        CHECK(false, "a machine (seed %d): a drum beside its body has a mark on its top", static_cast<int>(seed));
                            }
                    }
                    // the wheels and valves: no hub. Drawn, the pixel in the middle is of the colour of a spoke or of the rim: the
                    // same colour lies out along a spoke (or on the rim where it ends), not only in the middle
                    for (const Round& r : rounds) {
                        if (r.what != Round::wheel) continue;
                        ++wheels;
                        const Image img = draw_object(s, Tint{0, 3, 0}, 1, 0, frame, T);
                        const int M = object_reach(k.name, T);
                        const int cx = static_cast<int>(std::floor(r.x)) + M, cy = static_cast<int>(std::floor(r.y)) + M;
                        const uint32_t middle = img.get(cx, cy);
                        bool spoke = false;
                        for (int n = 0; n < r.spokes && !spoke; ++n) {
                            double sn = 0, cs = 1;
                            detmath::sincos_sym(r.turn + static_cast<double>(n) / r.spokes, sn, cs);
                            for (double d = 1.5; d <= std::max(1.5, r.r - 0.5) && !spoke; d += 0.5)
                                spoke = img.get(static_cast<int>(std::floor(r.x + d * sn)) + M, static_cast<int>(std::floor(r.y - d * cs)) + M) == middle;
                        }
                        if ((alpha(middle) == 0 || !spoke) && ++hubs <= 8)
                            CHECK(false, "a %s (seed %d) at %d, frame %d: the middle of its wheel (%d spokes, radius %.1f) is %s", k.name, static_cast<int>(seed), T, frame, r.spokes,
                                  r.r, alpha(middle) == 0 ? "open" : "a dot of its own colour, which no spoke shares");
                    }
                }
            }
        }
    CHECK(pairs == 0 && hubs == 0 && wheels > 100 && side_tops > 0, "%d objects drawn, %d pairs of round things side by side, %d wheels of which %d with a hub",
          objects, pairs, wheels, hubs);
}
