// Tile generator: objects that stand among the buildings (see objects.hpp).
// The kinds live in files of their own (objects_everyday.cpp, objects_steam.cpp,
// objects_machine.cpp); this one lists them and does what they share: their
// choices and checks, an object drawn alone, where things keep off them, and
// all that stands on a map drawn together.
#include "spritegen/tiles/objects.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/tiles/craft.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/lines.hpp"

namespace spritegen::tiles {

namespace building_detail {

namespace {

const std::vector<const ObjectDef*>& defs() {
    static const std::vector<const ObjectDef*> all = {&crate_def(),  &barrel_def(), &lamp_def(),    &sign_def(),     &goods_def(),
                                                      &boiler_def(), &tank_def(),   &engine_def(),  &machine_def(),  &console_def(),
                                                      &rack_def(),   &antenna_def(), &coil_def()};
    return all;
}

std::string kind_names() {
    std::string s;
    for (const ObjectDef* d : defs()) s += (s.empty() ? "" : ", ") + std::string(d->info.name);
    return s;
}

Look look_of(const Tint& tint, int weather, int frame, uint64_t seed) {
    Look look;
    look.weather = std::clamp(weather, 0, 2);
    look.frame = ((frame % kSmokeFrames) + kSmokeFrames) % kSmokeFrames;
    const Biome& biome = biome_of(tint);
    look.snowy = biome.snow;
    look.dusk = biome.lamps;
    look.seed = seed;
    return look;
}

}  // namespace

const ObjectDef* object_def(std::string_view name) {
    for (const ObjectDef* d : defs())
        if (name == d->info.name) return d;
    return nullptr;
}

bool on_rim(const Projection& view, double u, double v, double r, double w) {
    // inside the ellipse of the disc, outside the one w columns and w rows inside it
    const double across = r - w, back = r - view.run_of_rows(w);
    if (across <= 0 || back <= 0) return true;
    return (u / across) * (u / across) + (v / back) * (v / back) > 1.0;
}

int level_ring(Solids& so, V3 c, double r, double w, const Skin& skin) {
    // a disc as wide as the outer ellipse, open but for the ring: to the rays (its skin leaves the rest out) and to the light
    const Projection& V = so.view();
    const double ox = r + w / 2, oy = r + V.run_of_rows(w / 2), ix = r - w / 2, iy = r - V.run_of_rows(w / 2);
    const auto in_ring = [=](double u, double v) {
        if ((u / ox) * (u / ox) + (v / oy) * (v / oy) > 1.0) return false;
        return ix <= 0 || iy <= 0 || (u / ix) * (u / ix) + (v / iy) * (v / iy) > 1.0;
    };
    const int id = so.disc(c, std::max(ox, oy), [=](const Surf& f) -> Paint { return in_ring(f.u, f.v) ? skin(f) : Paint{kAir, 0}; });
    so.open(id, [=](const V3& q) { return !in_ring(q.x - c.x, q.y - c.y); });
    return id;
}

void finish(Solids& so, int first, int shadow_to) {
    // what glows in the inks of light (screens, keys, banks of lights, cores) is lit from within: no shade falls on it
    // and no outline darkens it
    Pic& p = so.pic();
    const Canvas before = p.c;
    so.shade(first, so.count());
    so.outline(first, so.count());
    for (std::size_t i = 0; i < p.c.px.size(); ++i) {
        const uint8_t r = before.px[i].ramp;
        if (r == kCyan || r == kAmber || r == kLime || r == kCrimson) p.c.px[i] = before.px[i];
    }
    so.shadow(first, shadow_to < 0 ? so.count() : shadow_to, kThingShade, kThingShade2);
}

int inlets(const Scale& S, Solids& so, const Building& b, const Look& look) {
    // (in the view of the object, which is the view of the line's own tile anchored elsewhere: its front edge on the
    // ground at y = Y, its back edge at y = back, the rows of the ground where the line's tiles have them, so that the
    // line and its inlet meet there on the screen, to the pixel)
    const Projection& V = so.view();
    const double W = S.T * b.w, Y = S.T * b.h, back = V.ground(0, 0).y;
    struct Part {
        bool round, along_x;
        V3 a, b;
        double half, height;
        double lo, hi;     // a conduit: the sides of its casing on the ground, across it (x, or y)
        int clip;          // the side of the rectangle beyond which nothing of it is drawn on the screen
        uint8_t metal;     // a pipe: 1 copper, 0 iron
    };
    std::vector<Part> inside, beyond;
    for (const Inlet& in : look.inlets) {
        const LineSection sec = line_section(in.conduit ? "conduit" : "pipe", S.T);
        if (sec.half <= 0) continue;
        // the point of the line's section that the probe follows: the axis of a pipe, the middle of the top of a
        // conduit's casing (a pipe from west to east lies on the middle of its ground row, a conduit's casing between
        // the edges of rows that its line's tile has: on the ground of the object's view, where those rows are)
        const double z = sec.height, mid = in.conduit ? (sec.north + sec.south) / 2.0 : 0.5, gy = V.ground(0, in.at + mid).y;
        // walk in from the edge until the object hides that point on the screen (its face, or its underside); then a
        // little further (a few pixels of the screen), so that the inlet goes in under what hides it
        const bool ns = in.side == kLineN || in.side == kLineS;
        const double span = ns ? Y - back : W;
        const auto at = [&](double t) {  // the point t pixels of the ground in from the edge
            if (in.side == kLineS) return V3{in.at, Y - t, z};
            if (in.side == kLineN) return V3{in.at, back + t, z};
            if (in.side == kLineW) return V3{t, gy, z};
            return V3{W - t, gy, z};
        };
        const double further = ns ? V.run_of_rows(S.d(2.0)) : S.d(2.0);
        double reach = span * 0.5;
        for (double t = 0.5; t < span; t += 1.0) {
            const V3 q = at(t);
            const int px = static_cast<int>(std::floor(q.x)), py = static_cast<int>(std::floor(V.row(q)));
            if (so.depth(px, py) > V.depth(q) + 0.25) {
                reach = std::min(span, t + further);
                break;
            }
        }
        // the sides of a conduit's casing, as the line's tiles lay them: columns across a run from north to south, rows of
        // the ground across one from west to east
        const double lo = ns ? in.at + sec.west : V.ground(0, in.at + sec.north).y, hi = ns ? in.at + sec.east : V.ground(0, in.at + sec.south).y;
        Part part{sec.round, !ns, at(0), at(reach), sec.half, sec.height, lo, hi, in.side, static_cast<uint8_t>(in.design == 1 ? 1 : 0)};
        inside.push_back(part);
        // beyond the edge, as far as the line's own tile shows it on the screen (only a run from north to south rises
        // over its edge on the screen: one from west to east meets its edge column for column): the run of the ground that
        // shows as many rows as the line rises
        if (ns) {
            const double out = V.run_of_rows(sec.height + sec.half + 2.0);
            part.b = part.a;
            part.a = in.side == kLineS ? V3{in.at, Y + out, z} : V3{in.at, back - out, z};
            beyond.push_back(part);
        }
    }
    const uint64_t id = b.seed;
    const auto draw = [&](const Part& q) {
        const int clip = q.clip;
        // (by the pixel of the screen a point is drawn on)
        const auto cut = [=](const Surf& f) {
            return (clip == kLineS && f.sy >= static_cast<int>(Y)) || (clip == kLineN && f.sy < 0) || (clip == kLineW && f.sx < 0) || (clip == kLineE && f.sx >= static_cast<int>(W));
        };
        // where a point lies along the line, in pixels of the screen as the line's own tiles count them: a column, or the
        // row of the ground under it
        const auto along_of = [=](const Surf& f) { return static_cast<int>(std::floor(q.along_x ? f.p.x : V.row(V3{f.p.x, f.p.y, 0}))); };
        if (q.round) {
            // a pipe in the colours of the line: copper that browns and then greens along its top with the years, or iron
            // that rusts from below, in runs along it as the line's own do
            const bool copper = q.metal == 1;
            const int run = S.pick(2, 3, 4);
            so.lying(q.a, q.b, q.half, [=](const Surf& f) -> Paint {
                if (cut(f)) return Paint{kAir, 0};
                if (look.snowy && f.n.z > 0.72) return Paint{kSnow, 7};
                const int up = f.n.z > 0.55 ? 2 : (f.n.z > -0.1 ? 1 : 0);
                const uint64_t h = hash3(id ^ 0x71ull, floor_div(along_of(f) + 4096, run), 71);
                const int tone = (q.along_x ? on_drum(f) : f).band;
                uint8_t ramp = copper ? static_cast<uint8_t>(kPipeCopper) : static_cast<uint8_t>(kPipeIron);
                if (copper && look.weather == 1) ramp = up == 2 && (h & 7) == 0 ? kPipeGreen : kPipeBrown;
                else if (copper && look.weather >= 2) ramp = up >= 1 || (h & 3) == 0 ? kPipeGreen : kPipeBrown;
                else if (!copper && look.weather == 1 && up == 0 && (h & 3) == 0) ramp = kPipeRust;
                else if (!copper && look.weather >= 2 && (up == 0 || (up == 1 && (h & 3) != 1))) ramp = kPipeRust;
                return Paint{ramp, tone};
            });
            return;
        }
        // a conduit: its casing, ribbed, in the colours of the line; the channel along its top dark where it goes in. Its
        // sides are the line's own (the line lies in the view of what stands too), so its top shows as many rows of the
        // screen across a run from west to east as the line's casing, and as many columns across one from north to south
        const V3 lo{q.along_x ? std::min(q.a.x, q.b.x) : q.lo, q.along_x ? q.lo : std::min(q.a.y, q.b.y), 0};
        const V3 hi{q.along_x ? std::max(q.a.x, q.b.x) : q.hi, q.along_x ? q.hi : std::max(q.a.y, q.b.y), q.height};
        const double mid_x = (lo.x + hi.x) / 2, mid_y = (lo.y + hi.y) / 2;
        const double half = q.along_x ? V.rows_back(q.hi - q.lo) / 2 : (q.hi - q.lo) / 2;  // the top across, in pixels of the screen
        const int rib = 4;
        so.box(lo, hi, [=](const Surf& f) -> Paint {
            if (cut(f)) return Paint{kAir, 0};
            const int along = along_of(f);
            if (f.face == Face::top) {
                const double across = q.along_x ? V.rows_back(f.p.y - mid_y) : f.p.x - mid_x;  // in pixels of the screen
                if (std::fabs(across) < S.pick(0.6, 1.0, 1.0)) return Paint{kConduitDark, 2};  // the channel, unlit
                int tone = across < -half + 1 ? 7 : (across > half - 1 ? 3 : 6);
                if (floor_mod(along, rib) == 0 && std::fabs(across) <= half - 1) tone -= 1;
                return Paint{kConduitCase, tone};
            }
            return Paint{kConduitDark, f.p.z > q.height - 1 ? 5 : (floor_mod(along, rib) == 0 ? 2 : (f.p.z < 1 ? 3 : 4))};
        });
    };
    for (const Part& q : inside) draw(q);
    const int first_beyond = so.count();
    for (const Part& q : beyond) draw(q);
    return first_beyond;
}

Image drawn_object(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame, const std::vector<Inlet>& inlets) {
    const ObjectDef* d = def_of(s);
    Pic p(S.T * s.w, S.T * s.h, S.px(d->info.reach));
    Look look = look_of(tint, weather, frame, s.seed);
    look.tile = S.T;
    look.inlets = inlets;
    // (what is drawn over it once it is rendered: the plants in the pots of a thing)
    std::vector<Overlay> overlays;
    look.tint = &tint;
    look.overlays = &overlays;
    d->draw(S, p, s, look);
    Image img = render(p.c, inks, sprite_smoothing(S.T));
    for (const Overlay& o : overlays) over_at(img, o.image, o.x + p.M, o.y + p.M);
    return img;
}

std::vector<Round> round_things(const Scale& S, const Building& s, int frame) {
    const ObjectDef* d = def_of(s);
    if (!d || !d->rounds) return {};
    return d->rounds(S, s, ((frame % kSmokeFrames) + kSmokeFrames) % kSmokeFrames);
}

}  // namespace building_detail

using namespace building_detail;

int object_reach(std::string_view kind, int tile) {
    const ObjectDef* d = object_def(kind);
    if (d) return scale_of(tile).px(d->info.reach);
    int most = 0;
    for (const ObjectDef* k : defs()) most = std::max(most, k->info.reach);
    return scale_of(tile).px(most);
}

const std::vector<ObjectKind>& object_kinds() {
    static const std::vector<ObjectKind> all = [] {
        std::vector<ObjectKind> out;
        for (const ObjectDef* d : defs()) out.push_back(d->info);
        return out;
    }();
    return all;
}

const ObjectKind* find_object_kind(std::string_view name) {
    for (const ObjectKind& k : object_kinds())
        if (name == k.name) return &k;
    return nullptr;
}

const std::vector<BuildingChoice>& object_choices(std::string_view kind) {
    static const std::map<std::string, std::vector<BuildingChoice>, std::less<>> all = [] {
        std::map<std::string, std::vector<BuildingChoice>, std::less<>> out;
        for (const ObjectDef* d : defs())
            for (const ObjectDef::Choice& c : d->choices) out[d->info.name].push_back(c.choice);
        return out;
    }();
    static const std::vector<BuildingChoice> none;
    const auto found = all.find(kind);
    return found == all.end() ? none : found->second;
}

int* object_choice(Building& b, std::string_view key) {
    const ObjectDef* d = def_of(b);
    if (!d) return nullptr;
    for (const ObjectDef::Choice& c : d->choices)
        if (key == c.choice.key) return &(b.*c.field);
    return nullptr;
}

int object_choice(const Building& b, std::string_view key) {
    Building copy = b;
    const int* v = object_choice(copy, key);
    return v ? *v : -1;
}

bool check_object(const Building& b, int W, int H, std::string& error) {
    const ObjectDef* d = def_of(b);
    if (!d) {
        error = "no kind of object called '" + b.kind + "' (there are: " + kind_names() + ")";
        return false;
    }
    const ObjectKind& k = d->info;
    const std::string name = "the " + b.kind + " at " + std::to_string(b.x) + ", " + std::to_string(b.y);
    if (b.w < k.min_w || b.h < k.min_h || b.w > k.max_w || b.h > k.max_h) {
        const std::string sizes = k.min_w == k.max_w && k.min_h == k.max_h ? std::to_string(k.w) + " x " + std::to_string(k.h) + " tiles"
                                                                             : std::to_string(k.min_w) + " x " + std::to_string(k.min_h) + " to " + std::to_string(k.max_w) +
                                                                                   " x " + std::to_string(k.max_h) + " tiles";
        const bool many = b.kind == "goods";  // (a kind that is named in the plural)
        const bool vowel = std::string("aeiou").find(b.kind[0]) != std::string::npos;
        error = name + (many ? " are " : " is ") + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles; " +
                (many ? b.kind + " are " : (vowel ? "an " : "a ") + b.kind + " is ") + sizes;
        return false;
    }
    if (d->refuse) {
        const std::string why = d->refuse(b);
        if (!why.empty()) {
            error = name + " is " + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles; " + why;
            return false;
        }
    }
    if (b.x < 0 || b.y < 0 || b.x + b.w > W || b.y + b.h > H) {
        error = name + " (" + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles) does not lie inside the map of " + std::to_string(W) + " x " +
                std::to_string(H) + " tiles";
        return false;
    }
    for (const ObjectDef::Choice& c : d->choices) {
        const int v = b.*c.field;
        if (v < -1 || v >= static_cast<int>(c.choice.values.size())) {
            error = name + ": its " + c.choice.key + " is " + std::to_string(v) + ", which is not one of the choices";
            return false;
        }
    }
    return true;
}

Building settled_object(const Building& b, uint64_t map_seed) {
    Building s = b;
    if (s.seed == 0) s.seed = mix64(map_seed ^ mix64(salt("object") + static_cast<uint64_t>(b.x) * 0x10001ull + static_cast<uint64_t>(b.y) * 0x1000193ull)) | 1;
    const ObjectDef* d = def_of(s);
    if (!d) return s;
    FeatureRng rng(s.seed, salt(s.kind + "_choices"));
    d->settle(s, rng);
    return s;
}

Image draw_object(const Building& b, const Tint& tint, uint64_t map_seed, int weather, int frame, int tile) {
    const Building s = settled_object(b, map_seed);
    if (!def_of(s)) return Image{};
    return drawn_object(scale_of(tile), s, tint, building_inks(tint), weather, frame);
}

std::vector<Box> object_ground(const Building& b) { return {{b.x, b.y, b.x + b.w, b.y + b.h}}; }

bool object_takes_line(std::string_view kind, std::string_view line) {
    if (line == "pipe") return kind == "boiler" || kind == "tank" || kind == "engine" || kind == "machine";
    if (line == "conduit") return kind == "console" || kind == "rack" || kind == "coil" || kind == "machine";
    return false;
}

bool object_takes_pipes(std::string_view kind) { return object_takes_line(kind, "pipe"); }

bool object_takes(const Building& b, std::string_view line) {
    if (b.thing < 0) return object_takes_line(b.kind, line);
    const ObjectRecord& r = thing_record(b.thing);
    if (r.takes == "both") return line == "pipe" || line == "conduit";
    if (!r.takes.empty()) return r.takes == line;
    for (const ThingLine& l : r.lines)
        if (l.word == "made") return object_takes_line(l.kind, line);
    return false;
}

bool object_moves(const Building& b, const Tint& tint, uint64_t map_seed) {
    const Building s = settled_object(b, map_seed);
    const ObjectDef* d = def_of(s);
    return d && d->moves(s, look_of(tint, 0, 0, s.seed));
}

int object_frames(const std::vector<Building>& objects, const Tint& tint, uint64_t map_seed) {
    for (const Building& b : objects)
        if (object_moves(b, tint, map_seed)) return kSmokeFrames;
    return 1;
}

std::vector<uint8_t> object_keep_out(const std::vector<Building>& objects, int W, int H, const Tint& tint, uint64_t map_seed, int weather, int tile,
                                     const std::vector<ObjectInlet>& inlets) {
    const int T = scale_of(tile).T, wide = W * T, high = H * T;
    std::vector<uint8_t> out(static_cast<std::size_t>(std::max(0, wide)) * static_cast<std::size_t>(std::max(0, high)), 0);
    if (objects.empty() || out.empty()) return out;
    // every pixel the objects draw in some frame of their loop, with their shadows and their steam
    const int frames = object_frames(objects, tint, map_seed);
    for (int f = 0; f < frames; ++f) {
        const Image drawn = draw_standing({}, objects, W, H, tint, map_seed, weather, f, tile, inlets);
        for (int y = 0; y < high; ++y)
            for (int x = 0; x < wide; ++x)
                if ((drawn.get(x, y) >> 24) != 0) out[static_cast<std::size_t>(y) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(x)] = 1;
    }
    return out;
}

Image draw_standing(const std::vector<Building>& buildings, const std::vector<Building>& objects, int W, int H, const Tint& tint, uint64_t map_seed, int weather,
                    int frame, int tile, const std::vector<ObjectInlet>& inlets) {
    const Scale S = scale_of(tile);
    const int T = S.T, building_margin = S.px(kBuildingReach);
    Image img;
    img.resize(W * T, H * T);
    const Inks inks = building_inks(tint);
    struct Stand {
        Building b;
        bool object;
    };
    std::vector<Stand> all;
    for (const Building& b : buildings)
        if (kind_of(b.kind)) all.push_back({settled(b, map_seed), false});
    for (const Building& b : objects)
        if (def_of(b)) all.push_back({settled_object(b, map_seed), true});
    std::vector<std::size_t> order(all.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const Building &p = all[a].b, &q = all[b].b;
        return p.y + p.h != q.y + q.h ? p.y + p.h < q.y + q.h : p.x < q.x;
    });
    // what lies behind everything else first (the far sides of town walls), then all from north to south
    for (const std::size_t i : order) {
        const Stand& s = all[i];
        if (!s.object && kind_of(s.b.kind)->has_back)
            over_at(img, drawn(S, s.b, tint, inks, weather, frame, 1), s.b.x * T - building_margin, s.b.y * T - building_margin);
    }
    for (const std::size_t i : order) {
        const Stand& s = all[i];
        if (s.object) {
            const int object_margin = S.px(def_of(s.b)->info.reach);
            // the lines that run on into it: where each meets its rectangle, in its own pixels
            std::vector<Inlet> its;
            for (const ObjectInlet& in : inlets) {
                static const int kDx[4] = {0, 1, 0, -1}, kDy[4] = {-1, 0, 1, 0};
                int k = 0;
                while (k < 4 && in.side != (1u << k)) ++k;
                if (k == 4) continue;
                const int bi = in.x + kDx[k], bj = in.y + kDy[k];
                if (bi < s.b.x || bi >= s.b.x + s.b.w || bj < s.b.y || bj >= s.b.y + s.b.h) continue;
                const LineSection sec = line_section(in.line, T);
                Inlet inlet;
                inlet.side = static_cast<uint8_t>(1u << ((k + 2) % 4));  // it comes in by the side that faces the line
                inlet.conduit = in.line == "conduit";
                inlet.design = in.design;
                inlet.at = (k == 0 || k == 2) ? (bi - s.b.x) * T + sec.nx : (bj - s.b.y) * T + sec.ny;
                its.push_back(inlet);
            }
            over_at(img, drawn_object(S, s.b, tint, inks, weather, frame, its), s.b.x * T - object_margin, s.b.y * T - object_margin);
        }
        else over_at(img, drawn(S, s.b, tint, inks, weather, frame, kind_of(s.b.kind)->has_back ? 2 : 0), s.b.x * T - building_margin, s.b.y * T - building_margin);
    }
    return img;
}

int standing_frames(const std::vector<Building>& buildings, const std::vector<Building>& objects, const Tint& tint, uint64_t map_seed) {
    return std::max(building_frames(buildings, map_seed), object_frames(objects, tint, map_seed));
}

}  // namespace spritegen::tiles
