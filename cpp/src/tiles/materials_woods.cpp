// Tile generator: the grounds of the woods, top-down (see materials.hpp):
// the floor of a forest, and the leaves of a hedge.
#include "spritegen/tiles/materials.hpp"

#include <algorithm>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/draw.hpp"

namespace spritegen::tiles {

// ========================================================== forest floor ==
//
// What lies under trees: old leaves gone to earth, in the shade. Moss and
// low growth cover it in patches that branch the way coral does: the rule of
// that name grows them. Leaves of last autumn lie on it in drifts, twigs here
// and there, ferns where the moss is; and in a few places the sun comes
// through the crowns and lies on the ground in flecks.

namespace forest {
enum Ramps { kFloor, kMoss, kLitter, kTwig };
enum Kinds : uint8_t { kGround = 0, kGreen = 1, kOn = kCrisp };

// Fallen leaves: l a leaf in what light there is, m one in shade, e its shadow.
const Motif kLeaves[] = {
    {3, 2, {"ll.", ".me"}}, {2, 2, {"l.", "me"}}, {2, 1, {"lm"}}, {3, 2, {".l.", "lme"}}, {1, 2, {"l", "m"}}, {2, 2, {".l", "lm"}}, {1, 1, {"l"}},
};
// Twigs: t wood, e the shadow under it.
const Motif kTwigs[] = {
    {5, 3, {"tt...", "eettt", "...ee"}}, {4, 3, {"t...", "ett.", "..et"}}, {3, 3, {"..t", ".te", "te."}}, {5, 2, {"ttttt", ".eee."}}, {4, 2, {".ttt", "tee."}},
};
// Ferns and seedlings: f a frond in the light, g one in shade, r where it roots.
const Motif kFerns[] = {
    {5, 4, {"f...g", ".f.g.", "f.fg.", "..r.."}}, {3, 3, {"f.g", ".f.", ".r."}}, {5, 3, {"f..g.", ".fg.g", "..r.."}}, {3, 2, {"f.g", ".r."}}, {4, 3, {".f.g", "f.g.", ".r.."}},
};
// Flecks of sun: a the ground a tone lighter, b two.
const Motif kFlecks[] = {
    {3, 2, {"ab.", ".aa"}}, {2, 2, {"ba", "a."}}, {3, 2, {".a.", "aba"}}, {2, 1, {"ab"}}, {1, 1, {"a"}}, {3, 3, {".a.", "abb", ".a."}},
};
// Grit: d a darker grain, a a lighter one.
const Motif kGrit[] = {
    {1, 1, {"d"}}, {2, 1, {"dd"}}, {2, 2, {"d.", ".d"}}, {1, 1, {"a"}}, {2, 2, {".a", "d."}},
};
// Twigs and ferns of tiles of 16 pixels.
const Motif kTwigs16[] = {
    {3, 2, {"tt.", ".et"}}, {2, 2, {"t.", "et"}}, {3, 1, {"ttt"}}, {3, 2, {"ttt", ".ee"}}, {3, 2, {".tt", "te."}},
};
const Motif kFerns16[] = {
    {3, 2, {"f.g", ".r."}}, {3, 2, {"fg.", ".r."}}, {3, 2, {".fg", ".r."}}, {3, 2, {"f.g", ".r."}}, {3, 2, {"fg.", ".r."}},
};

Ink mark(char ch, Ink under) {
    switch (ch) {
        case 'l': return Ink{kLitter, 5, kOn};
        case 'm': return Ink{kLitter, 3, kOn};
        case 't': return Ink{kTwig, 5, kOn};
        case 'f': return Ink{kMoss, 7, kOn};
        case 'g': return Ink{kMoss, 5, kOn};
        case 'r': return Ink{kMoss, 3, kOn};
        // (the shadow of a thing belongs to the thing: where that is left out, so is its shadow)
        case 'e': return under.kind == kOn ? under : Ink{under.ramp, toned(under, -1).tone, kOn};
        case 'a': return under.kind == kOn ? under : toned(under, 1);
        case 'b': return under.kind == kOn ? under : toned(under, 2);
        case 'd': return under.kind == kOn ? under : toned(under, -1);
        default: return under;
    }
}
}  // namespace forest

Inks forest_inks(const Tint& t) {
    const double j = hue_jitter(t, "dirt_hue", 5.0);
    const double gj = hue_jitter(t, "grass_hue", 6.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::earth, 0.375, 0.046, 72 + j, 0.80));  // old leaves gone to earth
        k.add(ramp_of(t, Stuff::moss, 0.455, 0.100, 140 + gj));       // moss and low growth
        k.add(ramp_of(t, Stuff::litter, 0.540, 0.095, 58 + gj));      // the leaves of last autumn
        k.add(ramp_of(t, Stuff::wood, 0.300, 0.036, 50));             // twigs
    } else {
        k.add(ramp_of(t, Stuff::earth, 0.350, 0.040, 52 + j, 0.80));
        k.add(ramp_of(t, Stuff::moss, 0.425, 0.082, 160 + gj));
        k.add(ramp_of(t, Stuff::litter, 0.500, 0.080, 50 + gj));
        k.add(ramp_of(t, Stuff::wood, 0.280, 0.036, 40));
    }
    return k;
}

Canvas draw_forest(Layout& L, const Where& where) {
    using namespace forest;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const Cover covered{where.cover, L.wrap()};
    const Style& style = style_in(where);
    // Large scale: the litter lies lighter where a little light gets through
    // and darker in the hollows (two fields of blobs: three tones, the
    // lightest in few places); and the green of the patches, grown by Coral
    // (B3/S45678): most of the noise it starts from dies in the first steps,
    // and what is left grows arms.
    const LifeRule vote = life_rule("B5678/S45678");
    const Grid a = masses(L, 1, 0.5, style), b = masses(L, 2, 0.43, style);
    const Grid green = L.blobs(3, life_rule("B3/S45678"), 0.405, 40);
    Canvas c(w, h, Ink{}, L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * w + x;
            const int mass = a.v[i] + b.v[i];
            if (!green.v[i]) {
                c.px[i] = Ink{kFloor, static_cast<uint8_t>(4 + mass), kGround};
                continue;
            }
            // a cushion: lit where it rises from the ground toward the light, dark where it ends away from it
            const bool lit = !at(green, x - 1, y) || !at(green, x, y - 1), dark = !at(green, x + 1, y) || !at(green, x, y + 1);
            c.px[i] = Ink{kMoss, static_cast<uint8_t>(4 + (mass > 0) + (lit && !dark) - dark), kGreen};
        }
    // Small scale: grit.
    for (const Spot& s : L.spots(4, 3.6, 2, 2)) {
        if (!kept(s.id, 2, 16, style.grit, s.id >> 48)) continue;
        stamp(c, kGrit[(s.id >> 8) % (sizeof kGrit / sizeof kGrit[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    // Flecks of sun, a few together where the crowns let it through.
    const Grid sunny = L.blobs(5, vote, 0.40, 10);
    for (const Spot& s : L.spots(6, 4.6, 3, 3)) {
        if (at(sunny, s.x + 1, s.y + 1) == 0 || (s.id & 7) >= 5u) continue;
        stamp(c, kFlecks[(s.id >> 8) % (sizeof kFlecks / sizeof kFlecks[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    // Medium scale: last autumn's leaves, in drifts; twigs; ferns in the moss.
    // (Smaller tiles: smaller twigs and ferns, as many to a tile.)
    const Scale S = L.scale();
    const Grid drift = L.blobs(7, vote, drifts(0.41, style.twigs), 8);
    for (const Spot& s : L.spots(8, S.sparse(4.4), 3, 2)) {
        if (!covered(s.x + 1, s.y + 1) || at(green, s.x + 1, s.y + 1)) continue;  // (none on the moss)
        const bool thick = at(drift, s.x + 1, s.y + 1) != 0;
        if (!kept(s.id, thick ? 11 : 1, 16, style.twigs, s.id >> 48)) continue;
        stamp(c, kLeaves[(s.id >> 8) % (sizeof kLeaves / sizeof kLeaves[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    const int mid = S.small() ? 1 : 2;  // the middle column of a twig or a fern
    for (const Spot& s : L.spots(9, S.d(10.0), S.small() ? 3 : 5, S.small() ? 2 : 3)) {
        if (s.rank == 0 || !covered(s.x + mid, s.y + 1) || !kept(s.id + 3, 3, 4, style.twigs, s.id >> 48)) continue;
        stamp(c, (S.small() ? kTwigs16 : kTwigs)[(s.id >> 8) % (sizeof kTwigs / sizeof kTwigs[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    for (const Spot& s : L.spots(10, S.d(7.0), S.small() ? 3 : 5, S.small() ? 2 : 4)) {
        const Motif& m = (S.small() ? kFerns16 : kFerns)[(s.id >> 8) % (sizeof kFerns / sizeof kFerns[0])];
        const int fx = s.x + mid, fy = s.y + m.h - 1;  // where it roots
        if (s.rank == 0 || !covered(fx, fy)) continue;
        if (!kept(s.id, at(green, fx, fy) ? 9 : 1, 16, style.twigs, s.id >> 48)) continue;
        stamp(c, m, s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    return c;
}

// ================================================================= hedge ==
//
// Leaves, clipped: seen from above, and from the front where the hedge
// stands up from the ground (see Face::hedge and Where::front). They lie in
// clumps, each of one flat tone, the higher over the lower; a clump throws a
// line of shade on the one below and to the right of it. Where the leaves
// catch more light and where less is laid out by two fields of blobs, as in
// the grass. The clumps are stamped, so that those along the border of the
// hedge are whole and its outline is one of leaves. From the front the same
// clumps stand in their own shade: in the darkest of the greens, and in
// three tones in place of six.

namespace hedge {
enum Ramps { kPlain, kSun, kShade };
enum Kinds : uint8_t { kUnder = 0, kLeaves = kCrisp };

struct Level {
    uint8_t ramp, tone;
};
const Level kLevels[] = {{kShade, 4}, {kPlain, 4}, {kPlain, 5}, {kSun, 5}, {kSun, 6}, {kSun, 7}};

struct Clump {
    double x = 0, y = 0, r = 4;
    int level = 2;
    int lobes = 6;
    double turn = 0;
    uint32_t z = 0;
};

const int kFootW = 13, kFootH = 11;  // the footprint of a clump

bool covers(const Clump& c, int x, int y) {
    const double dx = x + 0.5 - c.x, dy = (y + 0.5 - c.y) * 1.2;
    const double d2 = dx * dx + dy * dy;
    const double far = c.r + 0.8, near = c.r - 0.8;
    if (d2 > far * far) return false;
    if (near > 0 && d2 <= near * near) return true;
    const double edge = c.r + 0.8 * detmath::cos_turns(c.lobes * detmath::atan2_turns(dy, dx) + c.turn);
    return d2 <= edge * edge;
}
}  // namespace hedge

Inks hedge_inks(const Tint& t) {
    const Inks leaf = foliage_inks(t);
    Inks k;
    for (int i = 0; i < 3; ++i) k.add(leaf.ramps[static_cast<std::size_t>(i)]);
    return k;
}

Canvas draw_hedge(Layout& L, const Where& where) {
    using namespace hedge;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const LifeRule vote = life_rule("B5678/S45678");
    const Grid a = L.blobs(1, vote, 0.5, 10), b = L.blobs(2, vote, 0.5, 10);
    const Grid noise = L.noise(4);
    // The clumps: one to a spot whose middle lies on the hedge.
    std::vector<Clump> clumps;
    std::vector<int> own(static_cast<std::size_t>(w) * h, -1);  // per pixel: the clump that shows there
    const auto index = [&](int x, int y) -> long {
        if (wrap) {
            x = ((x % w) + w) % w;
            y = ((y % h) + h) % h;
        } else if (x < 0 || y < 0 || x >= w || y >= h) {
            return -1;
        }
        return static_cast<long>(y) * w + x;
    };
    // (Smaller tiles: smaller clumps, but not as much smaller as the tiles.)
    const Scale S = L.scale();
    const int foot_w = S.pick(11, kFootW, kFootW), foot_h = S.pick(9, kFootH, kFootH);
    for (const Spot& s : L.spots(3, S.sparse(4.4), foot_w, foot_h)) {
        const int mx = s.x + foot_w / 2, my = s.y + foot_h / 2;
        if (!covered(mx, my)) continue;
        Clump k;
        k.x = mx + 0.5 + (static_cast<int>(s.id & 3) - 1.5) * 0.3;
        k.y = my + 0.5;
        const int size = static_cast<int>((s.id >> 2) % 8);
        k.r = S.sparse(size < 2 ? 5.0 : (size < 6 ? 4.4 : 3.8));
        k.lobes = 5 + static_cast<int>((s.id >> 5) % 3);
        k.turn = static_cast<double>((s.id >> 8) & 255) / 256.0;
        k.z = static_cast<uint32_t>(s.id >> 40);
        const int mass = at(a, mx, my) + at(b, mx, my);
        const int mood = static_cast<int>((s.id >> 16) % 10);
        k.level = std::clamp(1 + mass + (mood == 0 ? 1 : (mood <= 2 ? -1 : 0)), 0, 5);
        const int n = static_cast<int>(clumps.size());
        clumps.push_back(k);
        for (int y = s.y; y < s.y + foot_h; ++y)
            for (int x = s.x; x < s.x + foot_w; ++x) {
                if (!covers(k, x, y)) continue;
                const long i = index(x, y);
                if (i < 0) continue;
                int& top = own[static_cast<std::size_t>(i)];
                if (top < 0 || clumps[static_cast<std::size_t>(top)].z < k.z) top = n;
            }
    }
    const auto own_at = [&](int x, int y) {
        const long i = index(x, y);
        return i < 0 ? -1 : own[static_cast<std::size_t>(i)];
    };
    const bool front = where.front;
    const auto plain_tone = [&](const Clump& k) { return front ? 4 + k.level / 2 : static_cast<int>(kLevels[k.level].tone); };
    // What is under the leaves, where a gap between the clumps shows it: deep shade.
    Canvas c(w, h, Ink{kShade, static_cast<uint8_t>(front ? 2 : 3), kUnder}, wrap);
    // The tone of every pixel of a clump: its own, a step darker in the shade
    // of a higher clump above or to the left of it, and darker along the
    // outline of the leaves: by one where it faces the light, by two where
    // it turns from it. (Reach: 1 pixel.)
    std::vector<int8_t> tone(own.size(), -1);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int me = own[static_cast<std::size_t>(y) * w + x];
            if (me < 0) continue;
            const Clump& k = clumps[static_cast<std::size_t>(me)];
            const auto higher = [&](int dx, int dy) {
                const int o = own_at(x + dx, y + dy);
                return o >= 0 && o != me && clumps[static_cast<std::size_t>(o)].z > k.z && clumps[static_cast<std::size_t>(o)].level >= k.level;
            };
            const auto bare = [&](int dx, int dy) { return own_at(x + dx, y + dy) < 0; };
            int t = plain_tone(k);
            if (bare(1, 0) || bare(0, 1)) t += restep(!front && k.level >= 2 ? -2 : -1, style_in(where));
            else if (bare(-1, 0) || bare(0, -1)) t += restep(-1, style_in(where));
            else if (higher(-1, -1) || higher(0, -1) || higher(-1, 0)) t -= 1;
            tone[static_cast<std::size_t>(y) * w + x] = static_cast<int8_t>(std::clamp(t, front ? 1 : 2, 8));
        }
    const auto tone_at = [&](int x, int y) {
        const long i = index(x, y);
        return i < 0 ? -1 : static_cast<int>(tone[static_cast<std::size_t>(i)]);
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * w + x;
            const int me = own[i];
            if (me < 0) continue;
            const Clump& k = clumps[static_cast<std::size_t>(me)];
            int t = tone[i];
            // Leaf marks: on a plain stretch of a clump, a leaf here and
            // there a tone off: darker in the light, lighter in the shade.
            // (Reach: 2 pixels, and with what the tones read 3.)
            const uint8_t r = at(noise, x, y);
            bool peak = (r & 3) != 0;
            for (int dy = -1; dy <= 1 && peak; ++dy)
                for (int dx = -2; dx <= 2 && peak; ++dx) peak = (dx == 0 && dy == 0) || at(noise, x + dx, y + dy) < r;
            if (peak) {
                bool plain = t == plain_tone(k);
                for (int dy = -1; dy <= 1 && plain; ++dy)
                    for (int dx = -1; dx <= 1 && plain; ++dx) plain = own_at(x + dx, y + dy) == me && tone_at(x + dx, y + dy) == t;
                if (plain) t += front || k.level <= 2 ? 1 : -1;
            }
            c.set_at(i, Ink{front ? static_cast<uint8_t>(kShade) : kLevels[k.level].ramp, static_cast<uint8_t>(t), kLeaves});
        }
    return c;
}

}  // namespace spritegen::tiles
