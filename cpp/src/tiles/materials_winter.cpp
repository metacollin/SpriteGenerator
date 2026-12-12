// Tile generator: winter grounds in full colour: snow and ice.
#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/tiles/draw.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

// ================================================================== snow ==
//
// Snow, mostly smooth. Its large masses are two whites, one a little blue:
// where the snow lies lower, less light falls on it. On it stand mounds, few
// and far apart: each is the heap that a rotor-router leaves when it sends
// some dozens of particles out from one place, every one following the
// arrows and turning each arrow that it leaves, to the first empty place.
// Such a heap is very nearly a disc; a mound is one heap, or two that lean
// on each other. A mound is known by its shadow: a blue crescent down and to
// the right of it, in two bands, and a white rim on the side of the light.
// The wind has drawn a few level strokes; here and there the snow glitters,
// and a twig pokes through.

namespace snow {
enum Ramps { kSnow, kShade, kTwig };
enum Kinds : uint8_t { kFlat = 0, kMound = 1 };
const int kHeap = 11;                  // the side of the table that a heap is heaped up on
const int kMoundW = 16, kMoundH = 13;  // room for two heaps

// The heap of 14 + 5 * size particles: kHeap x kHeap, nonzero where it lies.
// (On smaller tiles a smaller table, and particles in proportion to it.)
const int kHeaps = 10;
const Grid& heap(int size, int side = kHeap) {
    const auto make = [](int n) {
        std::vector<Grid> out;
        for (int k = 0; k < kHeaps; ++k) out.push_back(rotor_router(n, n, n == kHeap ? 14 + 5 * k : std::max(2, ((14 + 5 * k) * n * n + kHeap * kHeap / 2) / (kHeap * kHeap))));
        return out;
    };
    static const std::vector<Grid> of11 = make(kHeap), of8 = make(8), of6 = make(6);
    return (side == kHeap ? of11 : (side == 8 ? of8 : of6))[static_cast<std::size_t>(size % kHeaps)];
}

// ('t' in the light, 'u' its underside)
const Motif kTwigs[] = {{3, 2, {"t..", ".tu"}}, {2, 3, {".t", "t.", "u."}}, {1, 2, {"t", "u"}}, {3, 3, {"t..", ".tt", ".u."}}, {2, 2, {"t.", ".u"}}};
}  // namespace snow

Inks snow_inks(const Tint& t) {
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::snow, 0.915, 0.012, 245, 0.75));
        k.add(ramp_of(t, Stuff::snow, 0.830, 0.038, 255, 0.75));  // in shade: blue
        k.add(ramp_of(t, Stuff::wood, 0.520, 0.045, 62));           // twigs
    } else {
        k.add(ramp_of(t, Stuff::snow, 0.905, 0.014, 222, 0.75));
        k.add(ramp_of(t, Stuff::snow, 0.815, 0.042, 236, 0.75));
        k.add(ramp_of(t, Stuff::wood, 0.500, 0.035, 52));
    }
    return k;
}

Canvas draw_snow(Layout& L, const Where& where) {
    using namespace snow;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const Cover covered{where.cover, L.wrap()};
    const LifeRule vote = life_rule("B5678/S45678");
    // Large scale: where the snow lies higher.
    const Grid raised = L.blobs(1, life_rule("B4678/S35678"), 0.5, 30);
    // Medium scale: mounds. (Smaller tiles: smaller ones, as many to a tile.)
    const Scale S = L.scale();
    const int side = S.pick(6, 8, kHeap);
    Grid heaped(w, h);
    for (const Spot& s : L.spots(6, S.d(19.0), S.px(kMoundW), S.px(kMoundH))) {
        if ((s.id & 7) >= 5u) continue;
        const auto put = [&](int size, int ox, int oy) {
            const Grid& g = heap(size, side);
            for (int j = 0; j < side; ++j)
                for (int i = 0; i < side; ++i)
                    if (g.get(i, j) != 0 && (L.wrap() || heaped.inside(s.x + ox + i, s.y + oy + j))) heaped.at(s.x + ox + i, s.y + oy + j) = 1;
        };
        const int size = static_cast<int>((s.id >> 8) % kHeaps);
        // (the two heaps keep to the mound's room: 5 and 3 places at 32)
        const int dx = static_cast<int>((s.id >> 16) % static_cast<uint64_t>(S.px(kMoundW) - side)), dy = static_cast<int>((s.id >> 20) % static_cast<uint64_t>(S.px(kMoundH) - side + 1));
        if (((s.id >> 24) & 1) == 0) {
            put(size, 2, 1);  // one heap
        } else {
            put(std::max(size, 3), ((s.id >> 28) & 1) ? 0 : dx, ((s.id >> 28) & 1) ? dy : 0);
            put(std::max(size, 3) - 3, ((s.id >> 28) & 1) ? 1 + dx : 0, ((s.id >> 28) & 1) ? 0 : dy);
        }
    }
    const auto high = [&](int x, int y) { return at(heaped, x, y) != 0; };
    // ... and the strokes of the wind, level, where the snow lies lower.
    TuringParams bands;
    bands.r1 = S.d(1.7);
    bands.r2 = S.d(4.2);
    bands.ratio = 1.12;
    bands.stretch_x = 3.6;
    const Grid ripple = L.pattern(2, bands);
    const Grid rippled = L.blobs(3, vote, 0.40, 10);
    const auto on = [&](const Grid& g, int x, int y) { return at(g, x, y) != 0; };
    const Ink kLow{kShade, 7, kFlat}, kHigh{kSnow, 7, kFlat};
    Canvas c(w, h, kLow, L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const bool up = at(raised, x, y) != 0;
            Ink ink = up ? kHigh : kLow;
            if (high(x, y)) {
                // white where it rises on the side of the light
                ink = Ink{kSnow, static_cast<uint8_t>(!high(x - 1, y) || !high(x, y - 1) ? 8 : 7), kMound};
            } else if (high(x - 1, y) || high(x, y - 1) || high(x - 1, y - 1)) {
                ink = Ink{kShade, 5, kFlat};  // its shadow falls down and to the right
            } else if (!S.small() && (high(x - 2, y - 2) || high(x - 2, y - 1) || high(x - 1, y - 2))) {
                ink = Ink{kShade, 6, kFlat};  // (a band of shadow, on small tiles)
            } else if (!up && (at(raised, x - 1, y) != 0 || at(raised, x, y - 1) != 0)) {
                // a step down: a line between the two whites, blue here and there
                ink = on(rippled, x, y) ? Ink{kShade, 6, kFlat} : Ink{kSnow, 5, kFlat};
            } else if (!up) {
                const auto foot = [&](int xx) { return on(rippled, xx, y) && at(raised, xx, y) == 0 && !on(ripple, xx, y) && on(ripple, xx, y - 1); };
                if (foot(x) && ((foot(x - 1) && foot(x + 1)) || (foot(x - 1) && foot(x - 2)) || (foot(x + 1) && foot(x + 2)))) ink = Ink{kShade, 6, kFlat};
            }
            c.set(x, y, ink);
        }
    // Small scale: glitter, and what pokes through the snow.
    for (const Spot& s : L.spots(4, 6.0, 1, 1)) {
        if ((s.id & 3) != 0 || !c.has(s.x, s.y) || !covered(s.x, s.y)) continue;
        const Ink under = c.get(s.x, s.y);
        if (under.ramp == kShade && under.tone == 7) c.set(s.x, s.y, Ink{kSnow, 8, kCrisp});
        else if (under.ramp == kSnow && under.tone == 7 && under.kind == kFlat) c.set(s.x, s.y, Ink{kShade, 7, kCrisp});
    }
    for (const Spot& s : L.spots(5, S.d(13.0), 3, 3)) {
        if (s.rank == 0 || (s.id & 15) >= 3u || !covered(s.x + 1, s.y + 2)) continue;
        stamp(c, kTwigs[(s.id >> 8) % (sizeof kTwigs / sizeof kTwigs[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, [](char ch, Ink) { return Ink{kTwig, static_cast<uint8_t>(ch == 't' ? 5 : 3), kCrisp}; });
    }
    return c;
}

// =================================================================== ice ==
//
// The ice of a pond. It is clear, in two blues that lie in large masses
// (where the water under it is deeper, it is darker). On it lies rime, in a
// few patches with edges like crystals: each is a region of Diamoeba
// (B35678/S5678), an automaton whose regions grow and shrink along
// diagonals, run from noise until most of them have gone. Hairline cracks
// run through the ice: two or three straight runs with a kink between them,
// pale, with the dark of the crack beside them. The light lies on the clear
// ice in slanted strokes, two and two.
//
// A patch of rime and a crack catch the eye, so they are put where a map of
// tiles does not bring them back at every other corner (see Spot::rank).

namespace ice {
enum Ramps { kIce, kRime, kDark };
enum Kinds : uint8_t { kClear = 0, kFrost = 1 };
// Sheen: strokes that rise to the right ('s' the long one, 't' the short one beside it).
const Motif kSheen[] = {
    {7, 5, {"....s..", "...s..t", "..s..t.", ".s.....", "s......"}},
    {6, 4, {"...s..", "..s..t", ".s..t.", "s....."}},
    {5, 4, {"...s.", "..s..", ".s..t", "s..t."}},
    {4, 3, {"..s.", ".s..", "s..."}},
};
// ... on tiles of 16 pixels
const Motif kSheen16[] = {
    {4, 3, {"..s.", ".s.t", "s.t."}},
    {3, 3, {"..s", ".s.", "s.t"}},
    {3, 2, {".s.", "s.t"}},
    {2, 2, {".s", "s."}},
};
const int kPatch = 18;  // the room of a patch of rime, and of a crack (for 32-pixel tiles)

// The patches of rime there are: the regions that Diamoeba leaves of a field
// of noise, each in the corner of a table of kPatch x kPatch. What is too
// small to hold three squares of three cells goes, and of the rest the
// corners (a patch is what lies beside the middle of such a square);
// pinholes close. (Smaller tiles have smaller rooms, 13 or 9 pixels, and
// take the smaller of the regions.)
const std::vector<Grid>& patches(int room = kPatch) {
    const auto make = [](int room) {
        const int n = 160;
        const Grid raw = life_like(random_grid(n, n, 0.45, FeatureRng(1, salt("ice_rime"))), life_rule("B35678/S5678"), 18);
        const auto around = [&](const Grid& g, int x, int y) {
            int count = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) count += g.get(x + dx, y + dy) != 0;
            return count;
        };
        Grid whole(n, n), core(n, n), rime(n, n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) whole.at(x, y) = around(raw, x, y) == 9;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) core.at(x, y) = whole.get(x, y) != 0 && around(whole, x, y) >= 3;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const bool beside = core.get(x, y) != 0 || core.get(x - 1, y) != 0 || core.get(x + 1, y) != 0 || core.get(x, y - 1) != 0 || core.get(x, y + 1) != 0;
                rime.at(x, y) = beside && (raw.get(x, y) != 0 || around(raw, x, y) >= 7);
            }
        // its regions, in the order in which their first cells come; those that touch the edge of the field are left out
        std::vector<Grid> out;
        Grid seen(n, n);
        for (int y0 = 1; y0 < n - 1; ++y0)
            for (int x0 = 1; x0 < n - 1; ++x0) {
                if (rime.get(x0, y0) == 0 || seen.get(x0, y0) != 0) continue;
                std::vector<std::pair<int, int>> cells{{x0, y0}};
                seen.at(x0, y0) = 1;
                bool cut = false;
                int left = x0, right = x0, top = y0, bottom = y0;
                for (std::size_t i = 0; i < cells.size(); ++i) {
                    const int x = cells[i].first, y = cells[i].second;
                    cut = cut || x == 0 || y == 0 || x == n - 1 || y == n - 1;
                    left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int nx = x + dx, ny = y + dy;
                            if (!rime.inside(nx, ny) || rime.get(nx, ny) == 0 || seen.get(nx, ny) != 0) continue;
                            seen.at(nx, ny) = 1;
                            cells.push_back({nx, ny});
                        }
                }
                if (cut || right - left >= room || bottom - top >= room || static_cast<int>(cells.size()) < std::max(5, 24 * room * room / (kPatch * kPatch))) continue;
                Grid g(room, room);
                for (const auto& cell : cells) g.at(cell.first - left, cell.second - top) = 1;
                out.push_back(std::move(g));
            }
        return out;
    };
    static const std::vector<Grid> of18 = make(kPatch), of13 = make(13), of9 = make(9);
    return room == kPatch ? of18 : (room == 13 ? of13 : of9);
}

// A crack in a table of kPatch x kPatch: it starts at the left, runs on to
// the right in two or three straight runs, each rising or falling one cell
// in every one, two or three, and at its first kink it may fork.
Grid crack(uint64_t id, int kPatch = ice::kPatch) {
    const Scale S{kPatch == 18 ? 32 : (kPatch == 13 ? 24 : 16)};  // (a crack of a smaller room runs shorter)
    Grid g(kPatch, kPatch);
    FeatureRng r(id, salt("ice_crack"));
    const auto run = [&](int& x, int& y, int length, int every, int rise) {
        for (int k = 0; k < length && g.inside(x, y); ++k) {
            g.at(x, y) = 1;
            ++x;
            if (every > 0 && k % every == every - 1) y += rise;
        }
    };
    int x = 0, y = kPatch / 2 - S.px(3) + r.below(S.px(7));
    int every = 1 + r.below(3), rise = r.chance(0.5) ? 1 : -1;
    const int runs = 2 + r.below(2);
    for (int k = 0; k < runs; ++k) {
        run(x, y, S.px(4) + r.below(S.px(4)), every, rise);
        if (k == 0 && r.chance(0.5)) {
            int bx = x, by = y;
            const int length = S.px(3) + r.below(S.px(3)), steep = 1 + r.below(2);
            run(bx, by, length, steep, -rise);  // a fork
        }
        // the kink: another slope, or level
        const int was = every * rise;
        do {
            every = r.below(4);
            rise = r.chance(0.5) ? 1 : -1;
        } while (every * rise == was);
    }
    return g;
}
}  // namespace ice

Inks ice_inks(const Tint& t) {
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::ice, 0.800, 0.052, 226, 0.8));
        k.add(ramp_of(t, Stuff::snow, 0.910, 0.016, 235, 0.75));  // rime, and the cracks
        k.add(ramp_of(t, Stuff::ice, 0.752, 0.060, 232, 0.8));    // over deeper water
    } else {
        k.add(ramp_of(t, Stuff::ice, 0.790, 0.046, 208, 0.8));
        k.add(ramp_of(t, Stuff::snow, 0.900, 0.018, 218, 0.75));
        k.add(ramp_of(t, Stuff::ice, 0.742, 0.054, 216, 0.8));
    }
    return k;
}

Canvas draw_ice(Layout& L, const Where& where) {
    using namespace ice;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    // Large scale: the two blues.
    const Grid deep = L.blobs(1, life_rule("B4678/S35678"), 0.5, 30);
    // Medium scale: rime and cracks, each turned one of eight ways. (Smaller
    // tiles: smaller ones, as many to a tile.)
    const Scale S = L.scale();
    const int kPatch = S.pick(9, 13, ice::kPatch);
    const std::vector<Grid>& rimes = patches(kPatch);
    Grid rime(w, h), cracked(w, h);
    const auto put = [&](Grid& into, const Grid& g, const Spot& s) {
        const bool flip_x = (s.id >> 16 & 1) != 0, flip_y = (s.id >> 17 & 1) != 0, turn = (s.id >> 18 & 1) != 0;
        for (int j = 0; j < kPatch; ++j)
            for (int i = 0; i < kPatch; ++i) {
                if (g.get(turn ? j : i, turn ? i : j) == 0) continue;
                const int x = s.x + (flip_x ? kPatch - 1 - i : i), y = s.y + (flip_y ? kPatch - 1 - j : j);
                if (wrap || into.inside(x, y)) into.at(x, y) = 1;
            }
    };
    for (const Spot& s : L.spots(2, S.d(15.0), kPatch, kPatch)) {
        if (s.rank == 0 || (s.id & 7) >= 2u) continue;
        put(rime, rimes[static_cast<std::size_t>((s.id >> 8) % rimes.size())], s);
    }
    for (const Spot& s : L.spots(3, S.d(15.0), kPatch, kPatch)) {
        if (s.rank == 0 || (s.id & 7) >= 3u) continue;
        put(cracked, crack(s.id, kPatch), s);
    }
    const auto white = [&](int x, int y) { return at(rime, x, y) != 0; };
    Canvas c(w, h, Ink{kIce, kMidTone, kClear}, wrap);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Ink ink{static_cast<uint8_t>(at(deep, x, y) ? kIce : kDark), kMidTone, kClear};
            if (white(x, y)) {
                // a crust with a lit edge, and a foot in shade
                const bool rim = !white(x - 1, y) || !white(x, y - 1), foot = !white(x + 1, y) || !white(x, y + 1);
                ink = Ink{kRime, static_cast<uint8_t>(rim ? 7 : (foot ? 4 : 6)), kFrost};
            } else if (at(cracked, x, y) != 0) {
                ink = Ink{kRime, 4, kClear};
            } else if (at(cracked, x - 1, y) != 0 || at(cracked, x, y - 1) != 0) {
                ink.tone = 4;  // the crack goes down into the ice
            }
            c.set(x, y, ink);
        }
    // Small scale: sheen.
    for (const Spot& s : L.spots(5, S.d(12.0), S.small() ? 4 : 7, S.small() ? 3 : 5)) {
        if ((s.id & 3) == 3u || !covered(s.x + (S.small() ? 1 : 3), s.y + (S.small() ? 1 : 2))) continue;
        const Motif& m = (S.small() ? kSheen16 : kSheen)[(s.id >> 8) % (sizeof kSheen / sizeof kSheen[0])];
        stamp(c, m, s.x, s.y, false, [](char ch, Ink under) {
            if (under.ramp == kRime || under.tone != kMidTone) return under;
            return Ink{under.ramp, static_cast<uint8_t>(ch == 's' ? 7 : 6), kCrisp};
        });
    }
    return c;
}

}  // namespace spritegen::tiles
