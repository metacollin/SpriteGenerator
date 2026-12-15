// Tile generator: the parts of things of records that are not boxes, drums and
// turnings (see craft.hpp): wheels, basins, drums that lie, horns, tusks,
// bones, shells, crystals, coils, nets, sails, awnings, plates and masks,
// piles of small things, flames, sparks, orbs, dishes and desks; what is light
// over a thing (flames, sparks, arcs, drips, streams, ripples, steam, smoke);
// and the hand-made kinds opened to a record (`made`).
//
// Every part is built of solids in the one view and dressed by the skin of
// objects_things.cpp, so that bands, friezes, patterns, glows and marks dress
// it as they dress a drum. What is curved (a horn, a tusk, a shell, a coil, a
// crook) is a bent tube (Solids::tube): round at every size, lit as a bent
// pipe is. Where a part is drawn simpler at 16 pixels it says so.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"
#include "things_internal.hpp"

namespace spritegen::tiles::building_detail {

namespace {

int cell(double v) { return thing_cell(v); }

// A skin that reads a tube's surface as the front of a part: `along` up it (so bands are rings round it and friezes
// run across it), the arc round it across it.
Skin along_skin(const PartSkin& P) {
    return [P](const Surf& f) {
        Surf g = f;
        g.p.z = P.z0 + f.u;
        g.p.x = P.x0 + P.w / 2 + f.v;
        return part_paint(P, g);
    };
}

Rect rect_at(double cx, double cy, double hw, double hd) { return Rect{cx - hw, cx + hw, cy - hd, cy + hd}; }

}  // namespace

bool Builder::emit_new(const ThingLine& l, const std::vector<int>& dress, double cx, double cy, double z0, double sc, uint64_t id, PartSkin& P, Placed& sp) {
    const std::string& k = l.kind;
    static const char* const kNew[] = {"wheel", "basin", "lying", "horn", "tusk", "bone", "shell", "crystal", "coil", "net", "sail", "awning", "plate", "pile", "flame", "spark", "orb", "dish", "desk"};
    bool known = false;
    for (const char* n : kNew) known = known || k == n;
    if (!known) return false;
    const Stuff of = P.of;
    const double turn = turned(dress, sc);  // in turns
    double w = even(l.number("wide") * sc);
    sp.cx = cx, sp.cy = cy, sp.z0 = z0, sp.w = w, sp.top_x = cx;
    sp.half = [w](double) { return w / 2; };
    P.see_through = of.material == glass;
    // glows and their lights
    const auto count_lights = [&](const DressSet& D) {
        for (const DressSet::Glow& g : D.glows) {
            ++out_.lights;
            if (g.ink == kLamp || g.ink == kBulb || g.moves > 0) out_.flickers = true;
            if (g.kind == 3) P.see_through = false;
            if (g.moves == 2) out_.moves = true;
        }
        if (turn != 0) out_.moves = true;
    };
    if (k == "wheel") {
        const double R = w / 2, rim = std::max(1.0, whole(l.number("thick") * sc)), depth = std::max(1.0, whole(l.number("deep") * sc));
        const int spokes = static_cast<int>(l.number("spokes"));
        const double hub = l.number("hub") > 0 ? std::max(1.0, whole(l.number("hub") * sc) / 2) : 0;
        const bool flat = l.number("flat") > 0;
        const std::string form = l.form.empty() ? "spoked" : l.form;
        P.x0 = cx - R, P.w = w, P.z0 = z0, P.h = flat ? depth : w, P.round = true;
        P.dress = dress_of(dress, w, P.h, sc, turn * detmath::kTau * R);
        count_lights(*P.dress);
        const Skin skin = skin_of(P);
        // the ways of its spokes or vanes, turned as far as the loop has turned it
        std::vector<std::pair<double, double>> ways;
        for (int s = 0; s < spokes; ++s) {
            double sn = 0, cs = 1;
            detmath::sincos_sym(turn / std::max(1, spokes) * spokes + static_cast<double>(s) / spokes, sn, cs);
            ways.push_back({sn, cs});
        }
        const double spoke = std::max(1.0, std::round(rim * 0.8)), blade = 0.42 / std::max(1, spokes);
        // what of its face is solid, at (u, v) from its middle (v up a wheel that stands, south across one that lies)
        const auto solid = [=](double u, double v) {
            const double d2 = u * u + v * v;
            if (d2 > R * R) return false;
            if (form == "solid") return true;
            if (hub > 0 && d2 <= hub * hub) return true;
            if (form == "spoked" && d2 >= (R - rim) * (R - rim)) return true;
            for (const auto& [dx, dz] : ways) {
                const double along = u * dx + v * dz, off = std::fabs(u * dz - v * dx);
                if (form == "spoked" && along > -0.5 * spoke && off <= 0.5 * spoke) return true;
                // a vane: a blade that widens outward, a part of a turn wide at its end
                if (form == "vanes" && along > 0 && off <= std::max(0.6, along * detmath::kTau * blade)) return true;
            }
            return false;
        };
        // the tone of its face: planks round a solid wheel, lit along its rim
        const bool small = S_.small();
        const auto face = [=](const Surf& f, double u, double v) -> Paint {
            Paint p = skin(f);
            const double d2 = u * u + v * v;
            if (d2 >= (R - std::max(1.0, rim * 0.6)) * (R - std::max(1.0, rim * 0.6)) && R >= 3) p.tone += 1;
            if (form == "solid" && R >= 4 && !small) {
                // a seam between two planks, turning with it
                for (const auto& [dx, dz] : ways) {
                    const double off = std::fabs(u * dz - v * dx), along = u * dx + v * dz;
                    if (along > hub + 1 && off < 0.5) p.tone -= 1;
                }
            }
            return p;
        };
        if (!flat) {
            const V3 c{cx, cy + depth / 2, z0 + R};
            const int shape = so_.lying(V3{cx, cy - depth / 2, z0 + R}, V3{cx, cy + depth / 2, z0 + R}, R, [=](const Surf& f) -> Paint {
                const double u = f.p.x - c.x, v = f.p.z - c.z;
                if (f.face != Face::south) return solid(u, v) || form == "spoked" ? skin(f) : Paint{kAir, 0};
                if (!solid(u, v)) return Paint{kAir, 0};
                return face(f, u, v);
            });
            so_.open(shape, [=](const V3& q) { return !solid(q.x - c.x, q.z - c.z); });
            if (hub > 0) so_.lying(V3{cx, cy - depth / 2 - 1, z0 + R}, V3{cx, cy + depth / 2 + 1, z0 + R}, hub, skin);
            sp.z1 = z0 + w;
            const double chord = std::max(1.0, std::sqrt(2 * R));
            sp.feet = {rect_at(cx, cy, chord, depth / 2)};
            sp.tops = {rect_at(cx, cy, chord, depth / 2)};
            sp.half = [=](double s) { return std::sqrt(std::max(0.0, R * R - (s - R) * (s - R))); };
        } else {
            const Projection& V = so_.view();
            const int shape = so_.cylinder(V3{cx, cy, z0}, R, depth, [=](const Surf& f) -> Paint {
                if (f.face != Face::top) return skin(f);
                if (!solid(f.u, f.v)) return Paint{kAir, 0};
                Paint p = face(f, f.u, f.v);
                if (on_rim(V, f.u, f.v, R, 1.0)) p.tone += 1;
                return p;
            });
            so_.open(shape, [=](const V3& q) { return q.z > z0 + depth - 0.5 && !solid(q.x - cx, q.y - cy); });
            sp.z1 = z0 + depth;
            sp.feet = sp.tops = {rect_at(cx, cy, R, R)};
        }
        return true;
    }
    if (k == "basin") {
        const bool square = l.form == "square";
        const double h = whole(l.number("tall") * sc), rim = std::max(1.0, whole(l.number("rim") * sc));
        const double d = l.number("deep") > 0 ? even(l.number("deep") * sc) : w, R = w / 2;
        P.x0 = cx - R, P.w = w, P.back = cy - d / 2, P.z0 = z0, P.h = h, P.round = !square, P.rim = 0;
        P.dress = dress_of(dress, w, h, sc, 0);
        count_lights(*P.dress);
        uint8_t liquid = 0;
        int ripple = 0;
        double level = 0.8;
        for (const int i : dress)
            if (line(i).word == "liquid") liquid = liquid_ink(line(i).of, r_), ripple = line(i).kind == "ripple" ? 1 : 0, level = line(i).number("level");
        if (ripple) out_.moves = true;
        const Skin skin = skin_of(P);
        // its floor, or the liquid in it at its level
        const double lz = z0 + std::max(1.0, std::min(h - 1, std::round(level * h)));
        PartSkin L = P;
        L.liquid = liquid, L.ripple = ripple, L.mouth = std::max(2.0, R - rim);
        const double inner = std::max(0.6, R - rim);
        const Skin floor = [=](const Surf& f) -> Paint {
            if (L.liquid) return liquid_at(L, f, f.p.x - cx, f.p.y - cy);
            Paint p = material_at(L.E, L.of, f, f.p.x - L.x0, 0, false);
            p.tone = 3;
            return p;
        };
        if (square) {
            const double hd = d / 2, t = rim, tv = std::max(1.0, so_.view().run_of_rows(t));
            so_.box(V3{cx - R, cy - hd, z0}, V3{cx + R, cy - hd + tv, z0 + h}, skin);
            so_.box(V3{cx - R, cy + hd - tv, z0}, V3{cx + R, cy + hd, z0 + h}, skin);
            so_.box(V3{cx - R, cy - hd, z0}, V3{cx - R + t, cy + hd, z0 + h}, skin);
            so_.box(V3{cx + R - t, cy - hd, z0}, V3{cx + R, cy + hd, z0 + h}, skin);
            so_.box(V3{cx - R + t, cy - hd + tv, z0}, V3{cx + R - t, cy + hd - tv, liquid ? lz : z0 + 1}, floor);
        } else {
            so_.cylinder(V3{cx, cy, z0}, R, h, skin, inner);
            so_.disc(V3{cx, cy, liquid ? lz : z0 + 1}, inner, floor);
        }
        sp.z1 = z0 + h;
        sp.feet = sp.tops = {rect_at(cx, cy, R, d / 2)};
        return true;
    }
    if (k == "lying") {
        const double tall = even(l.number("tall") * sc), r = tall / 2, zc = z0 + r;
        P.x0 = cx - w / 2, P.w = std::max(2.0, detmath::kTau * r / 2), P.z0 = z0, P.h = w, P.round = true;
        P.dress = dress_of(dress, P.w, w, sc, turn * detmath::kTau * r);
        count_lights(*P.dress);
        // its dress runs round it: a band is a hoop at its place along it
        const double west = cx - w / 2, along0 = P.z0, around0 = P.x0;
        const Skin skin = [P, west, along0, around0, r](const Surf& f) {
            Surf g = on_drum(f);
            g.p.z = along0 + (f.p.x - west);
            g.p.x = around0 + P.w / 2 + (f.face == Face::side ? f.v - r * 1.2 : f.u);
            return part_paint(P, g);
        };
        if (l.form.empty() || l.form == "drum") {
            so_.lying(V3{cx - w / 2, cy, zc}, V3{cx + w / 2, cy, zc}, r, skin);
        } else {
            // a barrel that lies (round in the middle), or a capsule (round at its ends): a tube along it
            std::vector<V3> path;
            std::vector<double> radii;
            const int n = 10;
            const bool barrel = l.form == "barrel";
            const double ends = barrel ? 0 : r;
            for (int i = 0; i <= n; ++i) {
                const double a = static_cast<double>(i) / n, x = cx - w / 2 + ends + (w - 2 * ends) * a;
                path.push_back(V3{x, cy, zc});
                radii.push_back(barrel ? r * (0.82 + 0.18 * (1 - (2 * a - 1) * (2 * a - 1))) : r);
            }
            so_.tube(path, radii, skin);
        }
        sp.z1 = z0 + tall;
        sp.feet = {Rect{cx - w / 2, cx + w / 2, cy - std::max(1.0, r / 2), cy + std::max(1.0, r / 2)}};
        sp.tops = {Rect{cx - w / 2, cx + w / 2, cy - std::max(1.0, r / 2), cy + std::max(1.0, r / 2)}};
        sp.half = [=](double) { return w / 2; };
        return true;
    }
    if (k == "horn" || k == "tusk") {
        const double L = whole(l.number("tall") * sc), R0 = std::max(0.6, w / 2), way = (l.number("way") >= 0 ? 1.0 : -1.0) * mirror_, bend = l.number("bend");
        std::vector<V3> path;
        std::vector<double> radii;
        const int n = std::max(10, static_cast<int>(L / 2));
        if (k == "horn" && l.form == "spiral") {
            // a ram's horn: up from its foot, then round in a spiral that tightens, in the upright plane that faces the south
            // (its length runs round turns that shrink to a quarter: some 0.64 of a turn of its first radius each)
            const double turns = 0.75 + 1.5 * std::fabs(bend), rho0 = std::max(R0 * 1.6, L / (detmath::kTau * turns * 0.64));
            const double cxs = cx + way * rho0, czs = z0 + rho0 + R0 * 0.2;
            path.push_back(V3{cx, cy, z0 + R0 * 0.5});
            radii.push_back(R0);
            for (int i = 0; i <= n; ++i) {
                const double a = static_cast<double>(i) / n, phi = turns * a, rho = rho0 * (1 - 0.72 * a);
                double sn = 0, cs = 1;
                detmath::sincos_sym(phi, sn, cs);
                path.push_back(V3{cxs - way * rho * cs, cy, czs + rho * sn});
                radii.push_back(std::max(0.55, R0 * (1 - 0.85 * a)));
            }
        } else {
            // a horn or a tusk: up from its foot, bending toward its way as it goes, to a point
            const double ds = L / n, sweep = (k == "tusk" ? 0.3 : 0.75) * bend;
            double x = cx, z = z0;
            for (int i = 0; i <= n; ++i) {
                const double a = static_cast<double>(i) / n;
                path.push_back(V3{x, cy, z});
                radii.push_back(std::max(0.55, R0 * (1 - 0.9 * a)));
                double sn = 0, cs = 1;
                detmath::sincos_sym(sweep * a, sn, cs);
                x += way * sn * ds, z += cs * ds;
            }
        }
        double top = z0, top_x = cx;
        for (const V3& q : path)
            if (q.z > top) top = q.z, top_x = q.x;
        P.x0 = cx - R0, P.w = std::max(2.0, 2 * R0), P.z0 = z0, P.h = L, P.round = true;
        P.dress = dress_of(dress, P.w, L, sc, 0);
        count_lights(*P.dress);
        // ridged: rings round a horn, a tone darker, every few pixels along it (not at 16, where they would be noise)
        const bool ridged = k == "horn" && !S_.small();
        const int ridge = S_.pick(3, 3, 4);
        const Skin base = along_skin(P);
        so_.tube(path, radii, [=](const Surf& f) {
            Paint p = base(f);
            if (ridged && floor_mod(cell(f.u) + 4096, ridge) == 0) p.tone -= 1;
            return p;
        });
        sp.z1 = std::max(z0 + 1, std::round(top + radii.back()));
        sp.top_x = std::round(top_x);
        sp.feet = {rect_at(cx, cy, std::max(1.0, R0), std::max(1.0, R0))};
        sp.tops = {rect_at(std::round(top_x), cy, 1, 1)};
        sp.half = [=](double s) { return std::max(0.6, R0 * (1 - 0.9 * std::clamp(s / std::max(1.0, L), 0.0, 1.0))); };
        return true;
    }
    if (k == "bone") {
        const double L = whole(l.number("tall") * sc), kn = std::max(1.0, w / 2), shaft = std::max(0.6, kn * 0.5);
        P.x0 = cx - kn, P.w = std::max(2.0, 2 * kn), P.z0 = z0, P.h = L, P.round = true;
        P.dress = dress_of(dress, P.w, L, sc, 0);
        count_lights(*P.dress);
        const Skin skin = along_skin(P);
        if (l.form == "lying") {
            const double zc = z0 + kn, x0 = cx - L / 2 + kn, x1 = cx + L / 2 - kn;
            so_.tube({V3{x0, cy, zc}, V3{x1, cy, zc}}, {shaft, shaft}, skin);
            for (const double x : {x0, x1})
                for (const double side : {-1.0, 1.0}) so_.tube({V3{x, cy + side * kn * 0.55, zc}}, {kn * 0.62}, skin);
            sp.z1 = z0 + 2 * kn;
            sp.feet = sp.tops = {Rect{cx - L / 2, cx + L / 2, cy - kn, cy + kn}};
            sp.half = [=](double) { return L / 2; };
        } else {
            const double za = z0 + kn * 0.62, zb = z0 + L - kn * 0.62;
            so_.tube({V3{cx, cy, za}, V3{cx, cy, zb}}, {shaft, shaft}, skin);
            for (const double z : {za, zb})
                for (const double side : {-1.0, 1.0}) so_.tube({V3{cx + side * kn * 0.55, cy, z}}, {kn * 0.62}, skin);
            sp.z1 = z0 + L;
            sp.feet = sp.tops = {rect_at(cx, cy, kn, kn * 0.6)};
            sp.half = [=](double s) { return s < kn * 1.2 || s > L - kn * 1.2 ? kn * 1.15 : shaft; };
        }
        return true;
    }
    if (k == "shell") {
        const double h = whole(l.number("tall") * sc), R = w / 2;
        P.x0 = cx - R, P.w = w, P.z0 = z0, P.h = h, P.round = true;
        P.dress = dress_of(dress, w, h, sc, 0);
        count_lights(*P.dress);
        if (l.form.empty() || l.form == "spiral") {
            // a spiral that grows as it turns, in the upright plane that faces the south: whorls that lie on one another
            const double turns = l.number("turns"), outer = std::max(1.5, std::min(R, h / 2));
            const double growth = detmath::pow(0.18, 1.0 / std::max(1.0, turns));  // each turn this much smaller
            std::vector<V3> path;
            std::vector<double> radii;
            const int n = std::max(16, static_cast<int>(turns * 18));
            const V3 c{cx, cy, z0 + outer};
            for (int i = 0; i <= n; ++i) {
                const double a = turns * static_cast<double>(n - i) / n;  // from the inside out
                const double rho = outer * 0.62 * detmath::pow(growth, a);
                double sn = 0, cs = 1;
                detmath::sincos_sym(a + 0.25, sn, cs);
                path.push_back(V3{c.x + rho * cs, cy, c.z + rho * sn});
                radii.push_back(std::max(0.55, rho * 0.62));
            }
            const Skin base = along_skin(P);
            const int stripe = S_.pick(3, 4, 5);
            const bool small = S_.small();
            so_.tube(path, radii, [=](const Surf& f) {
                Paint p = base(f);
                if (!small && floor_mod(cell(f.u) + 4096, stripe) == 0) p.tone -= 1;
                return p;
            });
            sp.z1 = z0 + 2 * outer;
            sp.feet = {rect_at(cx, cy, std::max(1.0, outer * 0.5), std::max(1.0, outer * 0.3))};
            sp.tops = {rect_at(cx, cy, 1, 1)};
        } else if (l.form == "fan") {
            // a scallop: a fan that faces the south above its hinge, its ribs out from the hinge, its edge in scallops
            const int ribs = static_cast<int>(l.number("ribs"));
            const double Rf = std::max(2.0, std::min(R, h)), depth = std::max(1.0, std::round(Rf * 0.25)), zc = z0 + 1;
            const auto inside = [=](double u, double v) {
                if (v < 0) return false;
                const double d = std::sqrt(u * u + v * v), a = detmath::atan2_turns(u, v);
                const double scallop = Rf * (1 - 0.06 * (0.5 + 0.5 * detmath::cos_turns(a * ribs * 2)));
                return d <= scallop;
            };
            const Skin base = skin_of(P);
            const int shape = so_.lying(V3{cx, cy - depth / 2, zc}, V3{cx, cy + depth / 2, zc}, Rf, [=](const Surf& f) -> Paint {
                const double u = f.p.x - cx, v = f.p.z - zc;
                if (!inside(u, v)) return Paint{kAir, 0};
                Paint p = base(f);
                const double a = detmath::atan2_turns(u, v) * ribs * 2;
                const double fr = a - std::floor(a);
                if (Rf >= 4 && fr < 0.22) p.tone -= 1;
                if (Rf >= 4 && fr > 0.5 && fr < 0.72) p.tone += 1;
                return p;
            });
            so_.open(shape, [=](const V3& q) { return !inside(q.x - cx, q.z - zc); });
            sp.z1 = zc + Rf;
            sp.feet = {rect_at(cx, cy, 1, depth / 2)};
            sp.tops = {rect_at(cx, cy, 1, depth / 2)};
            sp.half = [=](double s) { return std::sqrt(std::max(0.0, Rf * Rf - s * s)); };
        } else {
            // a cone shell: a cone on its point's side, a spiral stripe round it
            const double turns = l.number("turns");
            const Skin base = skin_of(P);
            so_.revolve(V3{cx, cy, z0}, h, [=](double s) { return std::max(0.6, R * (1 - 0.92 * s / h)); }, [=](const Surf& f) -> Paint {
                Paint p = base(f);
                if (f.face != Face::top) {
                    const double a = detmath::atan2_turns(f.p.x - cx, f.p.y - cy) + turns * (f.p.z - z0) / std::max(1.0, h);
                    if (a - std::floor(a) < 0.3) p.tone -= 1;
                }
                return p;
            });
            sp.z1 = z0 + h;
            sp.feet = {rect_at(cx, cy, R, R)};
            sp.tops = {rect_at(cx, cy, 1, 1)};
            sp.half = [=](double s) { return std::max(0.6, R * (1 - 0.92 * s / h)); };
        }
        return true;
    }
    if (k == "crystal") {
        const double h = whole(l.number("tall") * sc), R = std::max(1.0, w / 2);
        const int facets = static_cast<int>(l.number("facets")), count = l.form == "cluster" ? static_cast<int>(l.number("count")) : 1;
        const double lean = l.form == "shard" ? (l.number("lean") != 0 ? l.number("lean") : 0.35) : l.number("lean");
        P.x0 = cx - R, P.w = 2 * R, P.z0 = z0, P.h = h, P.round = false;
        P.dress = dress_of(dress, 2 * R, h, sc, 0);
        count_lights(*P.dress);
        const Skin skin = skin_of(P);
        double top = z0, top_x = cx;
        for (int c = 0; c < count; ++c) {
            // the first in the middle; the others round it, smaller, leaning out
            const double a = (c + 0.5) / std::max(1, count - 1) + 0.13, out = c == 0 ? 0 : R * 1.05;
            const double size = c == 0 ? 1.0 : 0.45 + 0.3 * static_cast<double>(hash3(id, c, 0xc7) % 100) / 100.0;
            const double bx = cx + out * detmath::cos_turns(a), by = cy + out * 0.6 * detmath::sin_turns(a);
            const double r = std::max(1.0, R * (c == 0 ? 1.0 : 0.6) * size), hh = std::max(2.0, h * size), le = c == 0 ? lean : lean + (bx - cx) / std::max(1.0, R) * 0.35;
            const double shoulder = z0 + hh * (l.form == "shard" ? 0.55 : 0.72), apex_z = z0 + hh, apex_x = bx + le * hh;
            const double sx = le * (shoulder - z0);  // (the prism leans as a whole: its shoulder is aside of its foot)
            std::vector<HalfSpace> planes;
            std::vector<V3> corners;
            // (a point well inside it: each plane is turned so that it lies within; a point leans beyond its shoulder, so
            // which way a facet of its point faces is not told by its slope)
            const V3 within{bx + sx * 0.5, by, z0 + (shoulder - z0) * 0.5};
            const auto outward = [&within](V3 n, const V3& at) {
                return n.x * (within.x - at.x) + n.y * (within.y - at.y) + n.z * (within.z - at.z) > 0 ? V3{-n.x, -n.y, -n.z} : n;
            };
            for (int f = 0; f < facets; ++f) {
                const double t = (f + 0.5) / facets;
                corners.push_back(V3{bx + r * detmath::cos_turns(t), by + r * detmath::sin_turns(t), 0});
            }
            for (int f = 0; f < facets; ++f) {
                // a side: through two corners at the foot and the same two at the shoulder
                const V3 p0 = corners[static_cast<std::size_t>(f)], p1 = corners[static_cast<std::size_t>((f + 1) % facets)];
                const V3 a0{p0.x, p0.y, z0}, a1{p1.x, p1.y, z0}, b0{p0.x + sx, p0.y, shoulder};
                const V3 e1{a1.x - a0.x, a1.y - a0.y, a1.z - a0.z}, e2{b0.x - a0.x, b0.y - a0.y, b0.z - a0.z};
                V3 n{e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x};
                n = outward(n, a0);
                HalfSpace side;
                side.n = n, side.at = a0, side.face = Face::side, side.slope = f % 4;
                planes.push_back(side);
                // a facet of its point: through the two corners at the shoulder and the apex
                const V3 c0{p0.x + sx, p0.y, shoulder}, c1{p1.x + sx, p1.y, shoulder}, ap{apex_x, by, apex_z};
                const V3 f1{c1.x - c0.x, c1.y - c0.y, c1.z - c0.z}, f2{ap.x - c0.x, ap.y - c0.y, ap.z - c0.z};
                const V3 m = outward(V3{f1.y * f2.z - f1.z * f2.y, f1.z * f2.x - f1.x * f2.z, f1.x * f2.y - f1.y * f2.x}, c0);
                HalfSpace cap;
                cap.n = m, cap.at = c0, cap.face = Face::side, cap.slope = (f + 2) % 4;
                planes.push_back(cap);
            }
            HalfSpace down;
            down.n = V3{0, 0, -1}, down.at = V3{bx, by, z0}, down.face = Face::side, down.slope = 3;
            planes.push_back(down);
            const double reach = r + std::fabs(le) * hh + 1;
            so_.convex(planes, V3{bx - reach, by - r - 1, z0}, V3{bx + reach, by + r + 1, apex_z}, skin);
            if (apex_z > top) top = apex_z, top_x = apex_x;
        }
        sp.z1 = top;
        sp.top_x = std::round(top_x);
        sp.feet = {rect_at(cx, cy, R, R)};
        sp.tops = {rect_at(std::round(top_x), cy, 1, 1)};
        sp.half = [=](double s) { return R * (1 - 0.8 * std::clamp(s / std::max(1.0, h), 0.0, 1.0)); };
        return true;
    }
    if (k == "coil") {
        const double h = whole(l.number("tall") * sc), t = std::max(0.55, whole(l.number("thick") * sc) / 2);
        const double R = std::max(1.0, w / 2 - t), outer = std::max(1.0, std::min(R, h / 2 - t));
        // as many turns as it has, where a pixel of air can part them; fewer, where the tile is too small for that
        const double turns = std::max(1.0, std::min(l.number("turns"), (l.form == "spiral" ? outer : h - 2 * t) / (2 * t + 1.2)));
        P.x0 = cx - w / 2, P.w = w, P.z0 = z0, P.h = h, P.round = true;
        P.dress = dress_of(dress, w, h, sc, 0);
        count_lights(*P.dress);
        const Skin skin = along_skin(P);
        std::vector<V3> path;
        const int per = S_.pick(10, 14, 16), n = std::max(per, static_cast<int>(turns * per));
        if (l.form == "spiral") {
            // a flat spiral facing the south, from its middle out
            const V3 c{cx, cy, z0 + std::min(R, h / 2)};
            for (int i = 0; i <= n; ++i) {
                const double a = turns * i / n, rho = std::max(0.0, outer * static_cast<double>(i) / n);
                double sn = 0, cs = 1;
                detmath::sincos_sym(a + turn, sn, cs);
                path.push_back(V3{c.x + rho * cs, cy, c.z + rho * sn});
            }
            sp.z1 = c.z + outer + t;
            sp.feet = {rect_at(cx, cy, 1, 1)};
        } else {
            // a helix round its axis, rising from its foot to its top
            for (int i = 0; i <= n; ++i) {
                const double a = turns * i / n;
                double sn = 0, cs = 1;
                detmath::sincos_sym(a + turn, sn, cs);
                path.push_back(V3{cx + R * sn, cy + R * cs, z0 + t + (h - 2 * t) * i / n});
            }
            sp.z1 = z0 + h;
            sp.feet = {rect_at(cx, cy, R + t, R + t)};
        }
        bent(so_, path, t, skin);
        sp.tops = {rect_at(cx, cy, R + t, R + t)};
        return true;
    }
    if (k == "net") {
        const double h = whole(l.number("tall") * sc), c = std::max(2.0, std::round(l.number("cell") * T_ * sc)), t = std::max(1.0, whole(l.number("thick") * sc));
        P.x0 = cx - w / 2, P.w = w, P.z0 = z0, P.h = h;
        P.dress = dress_of(dress, w, h, sc, 0);
        count_lights(*P.dress);
        const Skin skin = skin_of(P);
        const bool web = l.form == "web";
        const double x0 = cx - w / 2, zc = z0 + h / 2;
        const int spokes = 8;
        const auto cord = [=](double x, double z) {
            const double u = x - x0, v = z - z0;
            if (u < 0 || u >= w || v < 0 || v >= h) return false;
            if (!web) return floor_mod(cell(u), cell(c)) < cell(t) || floor_mod(cell(v), cell(c)) < cell(t) || u >= w - t || v >= h - t;
            // a web: threads out from its middle, and rings round it
            const double du = x - cx, dv = (z - zc) * w / std::max(1.0, h), d = std::sqrt(du * du + dv * dv);
            if (d > w / 2) return false;
            const double a = detmath::atan2_turns(du, dv) * spokes, fr = a - std::floor(a);
            if (fr * d * detmath::kTau / spokes < t * 0.8 || (1 - fr) * d * detmath::kTau / spokes < t * 0.8) return true;
            return floor_mod(cell(d), cell(c)) < cell(t) && d > c * 0.5;
        };
        const int shape = so_.box(V3{x0, cy - 0.5, z0}, V3{x0 + w, cy + 0.5, z0 + h}, [=](const Surf& f) -> Paint {
            if (!cord(f.p.x, f.p.z)) return Paint{kAir, 0};
            return skin(f);
        });
        so_.open(shape, [=](const V3& q) { return !cord(q.x, q.z); });
        sp.z1 = z0 + h;
        sp.feet = {rect_at(cx, cy, w / 2, 1)};
        sp.tops = {rect_at(cx, cy, w / 2, 1)};
        return true;
    }
    if (k == "sail") {
        const double h = whole(l.number("tall") * sc), belly = l.number("belly");
        P.x0 = cx - w / 2, P.w = w, P.z0 = z0, P.h = h, P.of = of;
        P.dress = dress_of(dress, w, h, sc, 0);
        count_lights(*P.dress);
        const Skin skin = skin_of(P);
        const bool triangle = l.form == "triangle";
        const double x0 = cx - w / 2;
        const auto out = [=](double x, double z) {
            if (!triangle) return false;
            return (x - x0) / std::max(1.0, w) > (z - z0) / std::max(1.0, h) + 0.02;  // a triangle: its edge from the foot of its luff to its clew
        };
        const double bulge = std::max(1.0, std::round(belly * w * 0.4));
        const int shape = so_.box(V3{x0, cy - 0.5, z0}, V3{x0 + w, cy + bulge, z0 + h}, [=](const Surf& f) -> Paint {
            if (out(f.p.x, f.p.z)) return Paint{kAir, 0};
            Paint p = skin(f);
            // it bellies: lighter where it swells toward the light, darker along its leech
            const double u = (f.p.x - x0) / std::max(1.0, w);
            p.tone += u < 0.15 ? -1 : (u > 0.35 && u < 0.65 && belly > 0.1 ? 1 : 0);
            return p;
        });
        so_.open(shape, [=](const V3& q) { return out(q.x, q.z); });
        sp.z1 = z0 + h;
        sp.feet = {rect_at(cx, cy, w / 2, 1)};
        sp.tops = {rect_at(cx, cy, 1, 1)};
        return true;
    }
    if (k == "awning") {
        const double d = l.number("deep") > 0 ? even(l.number("deep") * sc) : w, tall = whole(l.number("tall") * sc), slope = l.number("slope");
        const double t = std::max(1.0, whole(0.05 * sc)), over = std::max(1.0, whole(0.06 * sc)), thick = std::max(1.0, whole(0.03 * sc));
        P.x0 = cx - w / 2, P.w = w, P.z0 = z0, P.h = tall;
        P.dress = dress_of(dress, w, tall, sc, 0);
        count_lights(*P.dress);
        // its four poles
        PartSkin Q = skin_base(Stuff{boards, P.of.ink, 0}, cx, cy, t, t, z0, tall, hash3(id, 4, 4));
        if (P.of.material != cloth && P.of.material != coat) Q.of = P.of;
        sp.feet.clear();
        for (const double sx : {-1.0, 1.0})
            for (const double sy : {-1.0, 1.0}) {
                const double px = std::round(cx + sx * (w / 2 - t)), py = cy + sy * (d / 2 - t);
                so_.box(V3{px - t / 2, py - t / 2, z0}, V3{px + t / 2, py + t / 2, z0 + tall}, skin_of(Q));
                sp.feet.push_back(Rect{px - t / 2, px + t / 2, py - t / 2, py + t / 2});
            }
        // its roof of cloth: one slope falling to the south, or a ridge; striped in its two paints
        Roof roof;
        roof.kind = l.form == "peaked" ? Roof::gable_x : Roof::lean_s;
        roof.x0 = cx - w / 2, roof.x1 = cx + w / 2, roof.y0 = cy - d / 2, roof.y1 = cy + d / 2;
        roof.zw = z0 + tall, roof.pitch = std::max(0.05, slope * 0.9), roof.over = over, roof.thick = thick;
        const uint8_t a = paint_ink(r_.paint), b = paint_ink(r_.trim);
        const int stripe = S_.pick(2, 3, 4);
        const bool cloth_roof = P.of.material == cloth || P.of.material == coat;
        const bool snowy = look_.snowy;
        const Skin roof_skin = [=](const Surf& f) -> Paint {
            if (snowy && f.face == Face::roof) return Paint{kSnow, 7};
            if (!cloth_roof) return part_paint(P, f);
            const int u = floor_div(cell(f.face == Face::roof ? f.u : f.u), stripe);
            return Paint{floor_mod(u, 2) ? b : a, f.band + (f.face == Face::south ? 0 : 0)};
        };
        add_roof(so_, roof, roof_skin);
        sp.z1 = std::max(z0 + tall + 1, std::round(roof.ridge()));
        sp.tops = {rect_at(cx, cy, w / 2, d / 2)};
        return true;
    }
    if (k == "plate") {
        const double h = whole(l.number("tall") * sc), depth = std::max(1.0, whole(l.number("deep") * sc));
        P.x0 = cx - w / 2, P.w = w, P.z0 = z0, P.h = h;
        P.dress = dress_of(dress, w, h, sc, 0);
        count_lights(*P.dress);
        const Skin skin = skin_of(P);
        const std::string form = l.form.empty() ? "round" : l.form;
        const double x0 = cx - w / 2, zc = z0 + h / 2, a = w / 2, b = h / 2;
        // a mask: its eyes and its mouth cut through it (its pattern, if it has one, painted round them)
        const double ex = 0.42 * a, ez = zc + 0.2 * b, er = std::max(0.8, 0.17 * a), mz = zc - 0.48 * b, mw = 0.36 * a, mh = std::max(0.6, 0.07 * b);
        const bool mask = form == "mask";
        const auto holed = [=](double x, double z) {
            if (!mask) return false;
            const double dx = std::fabs(x - cx) - ex, dz = z - ez;
            return dx * dx + dz * dz <= er * er || (std::fabs(x - cx) <= mw && std::fabs(z - mz) <= mh);
        };
        const auto inside = [=](double x, double z) {
            const double u = (x - cx) / std::max(0.5, a), v = (z - zc) / std::max(0.5, b);
            bool in = false;
            if (form == "square") in = std::fabs(u) <= 1 && std::fabs(v) <= 1;
            else if (form == "shield") in = std::fabs(u) <= 1 && v <= 1 && (v >= 0 || u * u + v * v <= 1);
            else in = u * u + v * v <= 1;
            return in && !holed(x, z);
        };
        const int shape = so_.box(V3{x0, cy - depth / 2, z0}, V3{x0 + w, cy + depth / 2, z0 + h}, [=](const Surf& f) -> Paint {
            if (!inside(f.p.x, f.p.z)) return Paint{kAir, 0};
            Paint p = skin(f);
            // its edge: lit above and to the west, dark below and to the east
            if (!inside(f.p.x - 1, f.p.z) || !inside(f.p.x, f.p.z + 1)) p.tone += 1;
            else if (!inside(f.p.x + 1, f.p.z) || !inside(f.p.x, f.p.z - 1)) p.tone -= 1;
            return p;
        });
        so_.open(shape, [=](const V3& q) { return !inside(q.x, q.z); });
        sp.z1 = z0 + h;
        sp.feet = {rect_at(cx, cy, form == "shield" ? 1.0 : std::max(1.0, a * 0.5), depth / 2)};
        sp.tops = {rect_at(cx, cy, std::max(1.0, a * 0.5), depth / 2)};
        return true;
    }
    if (k == "pile") {
        const double size = std::max(2.0, even(l.number("size") * sc)), d = l.number("deep") > 0 ? even(l.number("deep") * sc) : w, tall = whole(l.number("tall") * sc);
        const int cols = std::clamp(static_cast<int>(std::lround(w / size)), 1, 9), rows = std::clamp(static_cast<int>(std::lround(d / size)), 1, 9);
        // (as many levels of grains as its height takes, each as high as the height shares out: as high at every size)
        const int levels = std::clamp(static_cast<int>(std::lround(tall / (size * 0.8))), 1, 12);
        std::vector<int> height(static_cast<std::size_t>(cols * rows), 0);
        const auto at = [&](int i, int j) -> int& { return height[static_cast<std::size_t>(j * cols + i)]; };
        if (static_cast<int>(l.number("lay")) == 0) {
            // a sandpile: grains dropped on its middle, each rolling down to a neighbour while that is lower by two, until
            // the middle stands as high as the pile is to stand
            const int mi = cols / 2, mj = rows / 2;
            for (int grain = 0; grain < 1200 && at(mi, mj) < levels; ++grain) {
                int i = mi, j = mj;
                for (int step = 0; step < 32; ++step) {
                    static const int kD[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
                    bool rolled = false;
                    for (int k2 = 0; k2 < 4 && !rolled; ++k2) {
                        const int dir = static_cast<int>((hash3(id, grain, step) + static_cast<uint64_t>(k2)) % 4);
                        const int ni = i + kD[dir][0], nj = j + kD[dir][1];
                        if (ni < 0 || nj < 0 || ni >= cols || nj >= rows) continue;
                        if (at(ni, nj) + 2 <= at(i, j) + 1) i = ni, j = nj, rolled = true;
                    }
                    if (!rolled) break;
                }
                ++at(i, j);
            }
        } else {
            // grown from its middle: the cells taken first stand highest
            std::vector<int> when(height.size(), -1), order;
            const int start = (rows / 2) * cols + cols / 2;
            when[static_cast<std::size_t>(start)] = 0, order.push_back(start);
            for (int step = 1; step < cols * rows; ++step) {
                std::vector<int> next;
                for (int c = 0; c < cols * rows; ++c) {
                    if (when[static_cast<std::size_t>(c)] >= 0) continue;
                    const int i = c % cols, j = c / cols;
                    const auto taken = [&](int x, int y) { return x >= 0 && y >= 0 && x < cols && y < rows && when[static_cast<std::size_t>(y * cols + x)] >= 0; };
                    if (taken(i - 1, j) || taken(i + 1, j) || taken(i, j - 1) || taken(i, j + 1)) next.push_back(c);
                }
                if (next.empty()) break;
                const int c = next[static_cast<std::size_t>(hash3(id, step, 0xed) % next.size())];
                when[static_cast<std::size_t>(c)] = step, order.push_back(c);
            }
            for (std::size_t q = 0; q < order.size(); ++q) height[static_cast<std::size_t>(order[q])] = std::max(1, levels - static_cast<int>(levels * q / order.size()));
        }
        // the grains, each a small solid of its kind
        const std::string form = l.form.empty() ? "balls" : l.form;
        const double gx0 = cx - cols * size / 2 + size / 2, gy0 = cy - rows * size / 2 + size / 2;
        const double gh = form == "bricks" ? std::max(1.0, std::round(tall / std::max(1, levels))) : std::max(1.0, tall / std::max(1, levels));
        P.x0 = cx - w / 2, P.w = w, P.z0 = z0, P.h = tall;
        P.dress = dress_of(dress, w, tall, sc, 0);
        double top = z0;
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < cols; ++i)
                for (int lv = 0; lv < at(i, j); ++lv) {
                    const uint64_t gid = hash3(id, j * 16 + i, lv);
                    const double jx = S_.small() ? 0 : static_cast<double>(static_cast<int>(gid % 3) - 1);
                    const double x = std::round(gx0 + i * size + jx), y = gy0 + j * size, z = z0 + lv * gh;
                    PartSkin G = skin_base(P.of, x, y, size, size, z, gh, gid);
                    G.dress = P.dress;
                    const Skin gs = skin_of(G);
                    const double rad = size / 2;
                    if (form == "bricks") {
                        const bool across = (lv + i + j) % 2 == 0;
                        so_.box(V3{x - (across ? rad : rad * 0.5), y - (across ? rad * 0.5 : rad), z}, V3{x + (across ? rad : rad * 0.5), y + (across ? rad * 0.5 : rad), z + gh}, gs);
                    } else if (form == "logs") {
                        so_.lying(V3{x - rad * 1.1, y, z + rad * 0.8}, V3{x + rad * 1.1, y, z + rad * 0.8}, rad * 0.8, [=](const Surf& f) { return gs(on_drum(f)); });
                    } else if (form == "crates") {
                        so_.box(V3{x - rad * 0.9, y - rad * 0.9, z}, V3{x + rad * 0.9, y + rad * 0.9, z + size * 0.8}, [=](const Surf& f) -> Paint {
                            Paint p = gs(f);
                            const double u = f.face == Face::top ? f.u : f.u, v = f.face == Face::top ? f.v : f.v;
                            if (size >= 6 && (u < 1 || v < 1 || u > size * 1.8 - 1)) p.tone += 1;
                            return p;
                        });
                    } else if (form == "sacks") {
                        so_.revolve(V3{x, y, z}, gh, [=](double s) {
                            const double q = (s - 0.4 * gh) / (0.62 * gh);
                            return std::max(0.6, rad * std::sqrt(std::max(0.0, 1 - q * q)));
                        }, gs);
                    } else {
                        // balls, or stones: a little lumpy
                        const double lump = form == "stones" ? 0.75 + 0.25 * static_cast<double>(gid % 4) / 3 : 1.0;
                        so_.revolve(V3{x, y, z}, gh, [=](double s) {
                            const double q = 2 * s / gh - 1;
                            return std::max(0.6, rad * lump * std::sqrt(std::max(0.0, 1 - q * q)));
                        }, gs);
                    }
                    top = std::max(top, z + gh);
                }
        sp.z1 = std::max(z0 + 1, top);
        sp.feet = {rect_at(cx, cy, w / 2, d / 2)};
        sp.tops = {rect_at(cx, cy, size / 2, size / 2)};
        return true;
    }
    if (k == "flame") {
        const double h = whole(l.number("tall") * sc);
        out_.flames.push_back(Flame{V3{cx, cy, z0 + 1}, std::max(1.0, w / 2), light_ink(l.of), id, static_cast<int>(h)});
        ++out_.lights;
        out_.flickers = true, out_.moves = true;
        sp.z1 = z0 + h;
        sp.feet = sp.tops = {rect_at(cx, cy, 1, 1)};
        return true;
    }
    if (k == "spark") {
        Light lt;
        lt.what = Light::spark;
        lt.at = V3{cx, cy, z0 + w / 2};
        lt.r = std::max(1.0, w / 2);
        lt.points = static_cast<int>(l.number("points"));
        lt.ink = light_ink(l.of);
        lt.id = id;
        out_.lights_over.push_back(lt);
        ++out_.lights;
        out_.moves = true;
        sp.z1 = z0 + w;
        sp.feet = sp.tops = {rect_at(cx, cy, 1, 1)};
        return true;
    }
    if (k == "orb") {
        const double R = std::max(1.0, w / 2);
        P.x0 = cx - R, P.w = 2 * R, P.z0 = z0, P.h = 2 * R, P.round = true;
        P.dress = dress_of(dress, 2 * R, 2 * R, sc, turn * detmath::kTau * R);
        count_lights(*P.dress);
        so_.revolve(V3{cx, cy, z0}, 2 * R, [=](double s) { return std::max(0.6, std::sqrt(std::max(0.0, R * R - (s - R) * (s - R)))); }, skin_of(P));
        sp.z1 = z0 + 2 * R;
        sp.feet = sp.tops = {rect_at(cx, cy, 1, 1)};
        sp.half = [=](double s) { return std::sqrt(std::max(0.0, R * R - (s - R) * (s - R))); };
        return true;
    }
    if (k == "dish") {
        const double R = std::max(2.0, w / 2), depth = std::max(1.0, whole(l.number("deep") * sc)), tilt = l.number("tilt");
        // its face toward the south as it tilts, on a short mount
        double sn = 0, cs = 1;
        detmath::sincos_sym(0.25 * tilt, sn, cs);
        const V3 axis{0, sn, cs};
        const double rise = R * sn + depth * cs, mount = std::max(1.0, std::round(R * 0.25));
        const V3 back{cx, cy - sn * depth * 0.5, z0 + mount + R * sn + 1}, face{back.x + axis.x * depth, back.y + axis.y * depth, back.z + axis.z * depth};
        P.x0 = cx - R, P.w = 2 * R, P.z0 = z0, P.h = rise + mount;
        P.dress = dress_of(dress, 2 * R, P.h, sc, 0);
        count_lights(*P.dress);
        const Skin skin = skin_of(P);
        PartSkin M = P;
        M.lid = true;
        so_.cylinder(V3{cx, cy, z0}, std::max(1.0, R * 0.18), mount + R * sn + 1, skin_of(M));
        so_.rod(back, face, R, [=](const Surf& f) -> Paint {
            Paint p = skin(f);
            if (f.face != Face::south) return p;
            // the inside of the dish: hollow, so lit on the side away from the light, its rim lit
            const double d = std::sqrt(f.u * f.u + f.v * f.v);
            if (d >= R - 1) return Paint{p.ramp, p.tone + 1};
            p.tone += (f.u - f.v) / std::max(1.0, R) > 0.1 ? 1 : ((f.u - f.v) / std::max(1.0, R) < -0.3 ? -1 : 0);
            return p;
        });
        // its feed: a rod out of its middle, with a knob
        const double feed = std::max(2.0, R * 0.8);
        const V3 tip{face.x + axis.x * feed, face.y + axis.y * feed, face.z + axis.z * feed};
        so_.rod(face, tip, std::max(0.55, R * 0.08), skin_of(M));
        so_.tube({tip}, {std::max(0.8, R * 0.14)}, skin_of(M));
        sp.z1 = std::max(z0 + 1, std::round(std::max(tip.z, face.z + R * cs)));
        sp.feet = {rect_at(cx, cy, std::max(1.0, R * 0.18), std::max(1.0, R * 0.18))};
        sp.tops = {rect_at(cx, cy, 1, 1)};
        return true;
    }
    if (k == "desk") {
        const double d = l.number("deep") > 0 ? even(l.number("deep") * sc) : w, tall = whole(l.number("tall") * sc), back = std::max(tall, whole(l.number("back") * sc));
        P.x0 = cx - w / 2, P.w = w, P.back = cy - d / 2, P.z0 = z0, P.h = tall;
        // the front takes the panels, friezes and patterns; the slope the screens, keys, banks and gauges
        std::vector<int> on_front, on_slope;
        for (const int i : dress) {
            const std::string& word = line(i).word;
            (word == "screen" || word == "keys" || word == "bank" || word == "gauge" || word == "glow" ? on_slope : on_front).push_back(i);
        }
        P.dress = dress_of(on_front, w, tall, sc, 0);
        count_lights(*dress_of(on_slope, w, tall, sc, 0));
        // the slope: its dress laid on it as on a front, up the slope
        PartSkin Q = P;
        Q.h = back - tall + d * 0.5;
        Q.z0 = 0;
        Q.dress = dress_of(on_slope, w, std::max(2.0, Q.h), sc, 0);
        const Projection V = so_.view();
        const double y1 = cy + d / 2;
        const Skin front = skin_of(P);
        const bool snowy = look_.snowy;
        so_.wedge(V3{cx - w / 2, cy - d / 2, z0}, V3{cx + w / 2, cy + d / 2, z0 + tall}, z0 + back, [=](const Surf& f) -> Paint {
            if (f.face != Face::top) return front(f);
            if (snowy) return Paint{kSnow, 7};
            // up the slope from its south edge, in rows of the screen
            Surf g = f;
            g.face = Face::south;
            g.p.z = V.rows_back(y1 - f.p.y) + (f.p.z - z0 - tall);
            g.p.x = f.p.x;
            Paint p = part_paint(Q, g);
            return p;
        });
        sp.z1 = z0 + back;
        sp.feet = sp.tops = {rect_at(cx, cy, w / 2, d / 2)};
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- light over --

void flame_size(const Flame& f, int& columns, int& rows) {
    columns = std::max(1, static_cast<int>(std::lround(2 * f.r * 0.9)));
    rows = f.rows > 0 ? std::max(2, f.rows) : std::max(2, static_cast<int>(std::lround(columns * 1.2)) + 1);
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

void light_box(const Scale& S, const Projection& V, const Light& l, double& x0, double& y0, double& x1, double& y1) {
    const double x = l.at.x, row = V.row(l.at);
    switch (l.what) {
        case Light::spark:
            x0 = x - l.r - 1, x1 = x + l.r + 1, y0 = row - l.r - 1, y1 = row + l.r + 1;
            return;
        case Light::arcs:
            x0 = x - 1.6 * l.r - 1, x1 = x + 1.6 * l.r + 1, y0 = row - 1.8 * l.r - 1, y1 = row + 1;
            return;
        case Light::drip:
        case Light::pour:
        case Light::ripple:
            x0 = x - l.r - 2, x1 = x + l.r + 2, y0 = row - 2, y1 = V.row(l.to) + 2;
            return;
        default:
            x0 = x - S.d(24.0), x1 = x + S.d(36.0), y0 = row - S.d(62.0), y1 = row + S.d(4.0);
            return;
    }
}

void lights_over(const Scale& S, Pic& p, const Solids& so, const Light& l, const Look& look) {
    const Projection& V = so.view();
    const int frame = look.frame, dim = look.dusk ? 0 : 1;
    const int x = static_cast<int>(std::floor(l.at.x)), row = static_cast<int>(std::floor(V.row(l.at)));
    const double depth = V.depth(l.at);
    const auto put = [&](int px, int py, uint8_t ramp, int tone, double d) {
        if (so.depth(px, py) > d + 0.5) return;  // behind what stands nearer
        p.put(px, py, ramp, tone);
    };
    switch (l.what) {
        case Light::spark: {
            // a star of light, its rays long and short by turns in the loop
            const int r = std::max(1, static_cast<int>(std::lround(l.r)));
            const int len = (frame * l.speed) % 2 == 0 ? r : std::max(1, r * 2 / 3);
            put(x, row, l.ink, 8 - dim, depth);
            for (int k = 1; k <= len; ++k) {
                const int tone = (k * 2 > len ? 6 : 7) - dim;
                put(x + k, row, l.ink, tone, depth), put(x - k, row, l.ink, tone, depth), put(x, row + k, l.ink, tone, depth), put(x, row - k, l.ink, tone, depth);
                if (l.points >= 8 && k * 2 <= len) put(x + k, row + k, l.ink, tone - 1, depth), put(x - k, row - k, l.ink, tone - 1, depth), put(x + k, row - k, l.ink, tone - 1, depth),
                        put(x - k, row + k, l.ink, tone - 1, depth);
            }
            return;
        }
        case Light::arcs: {
            // arcs that leap from its top: walks of light, new in every frame of the loop
            const int arcs = 3, reach = std::max(3, static_cast<int>(std::lround(l.r)));
            for (int a = 0; a < arcs; ++a) {
                int ax = x, ay = row;
                const int way = a == 0 ? -1 : (a == 1 ? 1 : 0);
                for (int step = 0; step < reach + reach / 2; ++step) {
                    const uint64_t h = hash3(l.id ^ 0xa7c5ull, frame * 16 + a, step);
                    ay -= static_cast<int>(h % 3 == 0 ? 0 : 1);
                    ax += way + static_cast<int>(h % 5) / 2 - 1;
                    put(ax, ay, step % 3 == 0 ? static_cast<uint8_t>(kWhite) : l.ink, (step < reach ? 8 : 6) - dim, depth + 4);
                }
            }
            return;
        }
        case Light::drip: {
            // a drop that falls from the lip in the loop, and splashes where it lands
            const int bottom = static_cast<int>(std::floor(V.row(l.to)));
            const int fall = std::max(1, bottom - row);
            const int at = row + fall * ((frame * l.speed) % kSmokeFrames) / kSmokeFrames;
            put(x, row, l.ink, 6, depth + 2);
            put(x, at, l.ink, 7, depth + 2);
            if (fall > 4 && at + 1 < bottom) put(x, at + 1, l.ink, 6, depth + 2);
            if ((frame * l.speed) % kSmokeFrames == 0) put(x - 1, bottom - 1, l.ink, 7, depth + 2), put(x + 1, bottom - 1, l.ink, 7, depth + 2);
            return;
        }
        case Light::pour:
        case Light::ripple: {
            // a stream from the spout down to what it falls into, its light running down it; rings where it lands
            const int bottom = static_cast<int>(std::floor(V.row(l.to)));
            const int wide = S.pick(1, 2, 2);
            for (int y = row; y < bottom; ++y)
                for (int c = 0; c < wide; ++c) {
                    const int tone = floor_mod(y - row - frame * l.speed, 4) == 0 ? 7 : (c == 0 ? 6 : 5);
                    put(x + c, y, l.ink, tone, depth + 2);
                }
            const int rings = std::max(2, static_cast<int>(std::lround(l.r)));
            const double rr = 1 + (rings - 1) * static_cast<double>((frame * l.speed) % kSmokeFrames) / kSmokeFrames;
            for (int k = 0; k < 24; ++k) {
                const double a = k / 24.0;
                const int px = static_cast<int>(std::lround(x + 0.5 * wide + rr * detmath::cos_turns(a))), py = static_cast<int>(std::lround(bottom - 1 + 0.5 * rr * detmath::sin_turns(a)));
                put(px, py, l.ink, 7, depth + 2);
            }
            return;
        }
        case Light::steam:
        case Light::smoke: {
            if (l.what == Light::steam) {
                steam(S, p, l.at, (frame * l.speed) % kSmokeFrames, so);
                return;
            }
            // smoke: steam's puffs, in the heavy inks of a stack's smoke
            const Canvas before = p.c;
            steam(S, p, l.at, (frame * l.speed) % kSmokeFrames, so);
            for (std::size_t i = 0; i < p.c.px.size(); ++i) {
                if (p.c.px[i].ramp == before.px[i].ramp && p.c.px[i].tone == before.px[i].tone) continue;
                if (p.c.px[i].ramp == kSmoke) p.c.px[i].ramp = kSmokeHeavy;
                else if (p.c.px[i].ramp == kSmokeThin) p.c.px[i].ramp = kSmokeHeavyThin;
            }
            return;
        }
    }
}

// ------------------------------------------------- the hand-made kinds, opened --

const ObjectDef* made_def(const ObjectRecord& r) {
    for (const ThingLine& l : r.lines)
        if (l.word == "made") return object_def(l.kind);
    return nullptr;
}

MachineStyle machine_style(const ObjectRecord& r) {
    MachineStyle s;
    for (const ThingLine& l : r.lines) {
        if (l.word == "glow") s.light = light_ink(l.of);
        if (l.word != "machine") continue;
        if (l.kind == "volumes") s.box = l.number("box"), s.upright = l.number("upright"), s.lying = l.number("lying");
        if (l.kind == "tops") {
            static const char* const kTops[8] = {"none", "dome", "cone", "hopper", "housing", "stack", "dish", "wheel"};
            for (int k = 0; k < 8; ++k) s.tops[k] = l.number(kTops[k]);
        }
        if (l.kind == "shape") s.mirror = l.number("mirror"), s.tall = l.number("tall"), s.wide = l.number("wide"), s.deep = l.number("deep"), s.sides = l.number("sides"), s.plinth = l.number("plinth");
        if (l.kind == "faces") s.rule = static_cast<int>(l.number("rule")), s.cell = l.number("cell"), s.free = l.free;
        if (l.kind == "lights") {
            s.lights = static_cast<int>(l.number("count")), s.core = l.number("core");
            if (!l.of.empty()) s.light = light_ink(l.of);
        }
        if (l.kind == "pipes") s.pipes = static_cast<int>(l.number("count"));
        if (l.kind == "turns") s.wheel = l.number("wheel"), s.fan = l.number("fan");
    }
    return s;
}

void recolour_made(Pic& p, const ObjectRecord& r) {
    // what the kind is made of becomes the record's material; its paints the record's paints; its lights the record's light
    std::string of;
    uint8_t light = 0;
    for (const ThingLine& l : r.lines) {
        if (l.word == "made") of = l.of;
        if (l.word == "glow") light = light_ink(l.of);
    }
    const Stuff m = stuff_of(of.empty() ? "boards" : of, r);
    static const uint8_t kMaterialRamp[12] = {kWood, kWood, kThatch, kClay, kStone, kStonePale, kIron, kPlate, kCopper, kBrass, kSky, kSack};
    const uint8_t main = m.material == coat ? m.ink : m.material == cloth ? m.ink : kMaterialRamp[std::clamp(m.material, 0, 11)];
    const bool metal = m.material == iron || m.material == plates || m.material == copper || m.material == brass;
    const uint8_t coat_a = paint_ink(r.paint), coat_b = paint_ink(r.trim);
    std::vector<uint8_t> to(256);
    for (int i = 0; i < 256; ++i) to[static_cast<std::size_t>(i)] = static_cast<uint8_t>(i);
    const auto map = [&](uint8_t from, uint8_t into) { to[from] = into; };
    if (metal) {
        for (const uint8_t r0 : {kIron, kSteel, kPlate, kCopper, kBrass, kHull}) map(r0, main);
    } else {
        for (const uint8_t r0 : {kWood, kWoodWorn, kWoodOld, kBoard, kBoardPale, kBeam, kHull, kHullDark}) map(r0, main);
    }
    map(kGreen, coat_a), map(kBlue, coat_a), map(kRed, coat_b), map(kOchre, coat_b);
    map(kTin, coat_a), map(kTinGreen, coat_a), map(kTinRed, coat_b);
    if (light) for (const uint8_t r0 : {kLamp, kBulb, kCyan, kAmber, kLime, kCrimson}) map(r0, light);
    for (Ink& i : p.c.px)
        if (i.ramp != kAir) i.ramp = to[i.ramp];
}

}  // namespace spritegen::tiles::building_detail
