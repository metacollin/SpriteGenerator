// Tile generator checks for the full-colour pipeline:
//  * paint: ramps, canvases, blends
//  * antialias: what it may and may not touch
//  * layout: repeatable, spacing, ids
//  * draw: the shared drawing rules on known shapes
//  * materials: repeatable, and local (a layout that is moved gives the same picture, moved)
//  * lab: the lava loop is exact
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

int mod(int a, int n) { return ((a % n) + n) % n; }

long differing(const Image& a, const Image& b) {
    if (a.rgba.size() != b.rgba.size()) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

// largest difference between two colours in any channel
int channel_gap(uint32_t a, uint32_t b) {
    int gap = 0;
    for (int s = 0; s < 32; s += 8) gap = std::max(gap, std::abs(static_cast<int>((a >> s) & 255) - static_cast<int>((b >> s) & 255)));
    return gap;
}

double hue_degrees(uint32_t c) { return to_lch(rgba_to_oklab(c)).h * 360.0; }

Inks two_inks() {
    Inks k;
    k.add(make_ramp(0.45, 0.03, 60));
    k.add(make_ramp(0.75, 0.05, 80));
    return k;
}

const Ink kGroundInk{0, kMidTone, 0}, kFigureInk{1, kMidTone, 1};

// The figure fills the top of the canvas; its lower edge steps down one pixel every `run` pixels.
Canvas staircase(int run) {
    Canvas c(48, 24, kGroundInk, false);
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x)
            if (y < 4 + x / run) c.set(x, y, kFigureInk);
    return c;
}

// A layout that hands out another layout's content moved by (dx, dy).
class MovedLayout final : public Layout {
public:
    MovedLayout(Layout& base, int dx, int dy) : base_(base), dx_(dx), dy_(dy) {
        w_ = base.w();
        h_ = base.h();
        wrap_ = base.wrap();
    }
    Grid blobs(uint64_t key, const LifeRule& rule, double density, int steps) override {
        return shifted(base_.blobs(key, rule, density, steps), dx_, dy_);
    }
    Grid pattern(uint64_t key, const TuringParams& p, double density, int steps) override {
        return shifted(base_.pattern(key, p, density, steps), dx_, dy_);
    }
    Stones stones(uint64_t key, const SeedParams& s, const RaceParams& r) override {
        Stones st = base_.stones(key, s, r);
        Labels moved(w_, h_);
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) moved.at(x + dx_, y + dy_) = st.labels.get(x, y);
        st.labels = moved;
        for (int& x : st.home_x) x = mod(x + dx_, w_);
        for (int& y : st.home_y) y = mod(y + dy_, h_);
        return st;
    }
    std::vector<Spot> spots(uint64_t key, double min_dist, int fw, int fh) override {
        std::vector<Spot> v = base_.spots(key, min_dist, fw, fh);
        for (Spot& s : v) {
            s.x = mod(s.x + dx_, w_);
            s.y = mod(s.y + dy_, h_);
        }
        return v;
    }
    Grid noise(uint64_t key) override { return shifted(base_.noise(key), dx_, dy_); }
    uint64_t box_id(uint64_t key, int x, int y, int w, int h) override { return base_.box_id(key, x - dx_, y - dy_, w, h); }

private:
    Layout& base_;
    int dx_, dy_;
};

}  // namespace

TEST_SUITE(tiles_paint) {
    // ramps: nine tones from dark to light, built around tone 5
    for (const double hue : {30.0, 136.0, 240.0, 300.0})
        for (const double L : {0.20, 0.62, 0.93}) {
            const Ramp r = make_ramp(L, 0.11, hue);
            CHECK(r[kMidTone] == lch(L, 0.11, hue), "tone 5 is not the base colour (L %.2f, hue %.0f)", L, hue);
            for (int t = 1; t < kTones; ++t)
                CHECK(rgba_to_oklab(r[static_cast<std::size_t>(t)]).L > rgba_to_oklab(r[static_cast<std::size_t>(t - 1)]).L,
                      "tone %d is not lighter than tone %d (L %.2f, hue %.0f)", t, t - 1, L, hue);
        }
    // hue drift: shadows lean toward blue-violet, lights toward yellow; none when drift is 0
    {
        const Ramp green = make_ramp(0.62, 0.11, 136);
        CHECK(hue_degrees(green[1]) > hue_degrees(green[kMidTone]) + 10, "shadows of a green do not lean toward blue: %.1f against %.1f",
              hue_degrees(green[1]), hue_degrees(green[kMidTone]));
        CHECK(hue_degrees(green[7]) < hue_degrees(green[kMidTone]) - 5, "lights of a green do not lean toward yellow: %.1f against %.1f",
              hue_degrees(green[7]), hue_degrees(green[kMidTone]));
        const Ramp flat = make_ramp(0.62, 0.11, 136, 1.0, 0.0);
        for (int t = 1; t < kTones - 1; ++t)
            CHECK(std::abs(hue_degrees(flat[static_cast<std::size_t>(t)]) - hue_degrees(flat[kMidTone])) < 4.0, "a ramp without drift changes hue at tone %d", t);
        // contrast scales the steps
        const Ramp soft = make_ramp(0.62, 0.11, 136, 0.5);
        CHECK(rgba_to_oklab(soft[1]).L > rgba_to_oklab(green[1]).L && rgba_to_oklab(soft[7]).L < rgba_to_oklab(green[7]).L,
              "a ramp of lower contrast is not flatter");
    }
    // canvas: a torus wraps; an open canvas clamps reads and drops writes
    {
        const Ink base{0, kMidTone, 0}, mark{1, 2, 3};
        Canvas torus(4, 3, base, true);
        torus.set(-1, -1, mark);
        CHECK(torus.get(3, 2) == mark && torus.get(7, 5) == mark && torus.has(-5, 9), "a torus canvas does not wrap");
        Canvas open(4, 3, base, false);
        open.set(-1, 0, mark);
        open.set(4, 0, mark);
        open.set(0, 3, mark);
        int changed = 0;
        for (const Ink& i : open.px) changed += !(i == base);
        CHECK(changed == 0 && !open.has(4, 0), "an open canvas took a write beyond its edge");
        open.set(3, 2, mark);
        CHECK(open.get(9, 9) == mark && open.get(-3, 0) == base, "an open canvas does not clamp reads");
        open.tone(3, 2, 20);
        CHECK(open.get(3, 2).tone == kTones - 1, "tone steps are not clamped at the light end");
        open.tone(3, 2, -20);
        CHECK(open.get(3, 2).tone == 0, "tone steps are not clamped at the dark end");
    }
    // crisp details lie on top: the canvas keeps what was under them
    {
        const Ink ground{0, kMidTone, 0}, figure{1, 6, 1}, blade{1, 7, kCrisp}, tip{1, 8, kCrisp};
        Canvas c(5, 4, ground, false);
        CHECK(c.under.empty() && c.base(2, 2) == ground, "a fresh canvas has something under its pixels");
        c.set(2, 2, blade);
        CHECK(c.get(2, 2) == blade && c.base(2, 2) == ground, "a crisp pixel did not keep the ink under it");
        c.set(2, 2, tip);
        CHECK(c.get(2, 2) == tip && c.base(2, 2) == ground, "a second crisp pixel replaced the ink under the first");
        CHECK(c.base(1, 2) == ground && c.base(9, 9) == c.get(9, 9), "base of a plain pixel is not the pixel");
        // light and shadow fall on the detail and on the ground under it; a tone step moves the detail only
        c.shade(2, 2, -2);
        CHECK(c.get(2, 2).tone == 6 && c.base(2, 2).tone == kMidTone - 2, "shade did not move both layers");
        c.tone(2, 2, 1);
        CHECK(c.get(2, 2).tone == 7 && c.base(2, 2).tone == kMidTone - 2, "tone moved the ink under a crisp pixel");
        c.shade(0, 0, -1);
        CHECK(c.get(0, 0).tone == kMidTone - 1, "shade did not move a plain pixel");
        // any other ink replaces both
        c.set(2, 2, figure);
        CHECK(c.get(2, 2) == figure && c.base(2, 2) == figure, "plain ink did not replace a crisp pixel");
    }
    // render: the picture under the details is smoothed as if they were not there; they go on top unchanged
    {
        const Inks inks = two_inks();
        const Canvas plain = staircase(4);
        Canvas dressed = plain;
        const Ink blade{1, 8, kCrisp};
        int details = 0;
        for (int y = 0; y < dressed.h; ++y)
            for (int x = 0; x < dressed.w; ++x)
                if ((x * 7 + y * 3) % 11 == 0) {
                    dressed.set(x, y, blade);
                    ++details;
                }
        const Image a = render(plain, inks), b = render(dressed, inks);
        Image smoothed = resolve(plain, inks);
        antialias(smoothed, plain);
        CHECK(differing(a, smoothed) == 0, "render without details is not resolve and antialias");
        CHECK(differing(a, resolve(plain, inks)) > 0, "render did not smooth");
        long wrong_detail = 0, wrong_rest = 0;
        for (int y = 0; y < dressed.h; ++y)
            for (int x = 0; x < dressed.w; ++x) {
                if (dressed.get(x, y).kind == kCrisp) wrong_detail += b.get(x, y) != inks.ramps[1][8];
                else wrong_rest += b.get(x, y) != a.get(x, y);
            }
        CHECK(details > 20 && wrong_detail == 0, "%ld of %d crisp pixels lost their colour", wrong_detail, details);
        CHECK(wrong_rest == 0, "%ld pixels were smoothed differently because of crisp details near them", wrong_rest);
        SmoothOptions off;
        off.mode = Smooth::none;
        CHECK(differing(render(dressed, inks, off), resolve(dressed, inks)) == 0, "render without smoothing is not resolve");
    }
    // resolve and mix
    {
        const Inks inks = two_inks();
        Canvas c(3, 2, kGroundInk);
        c.set(1, 1, Ink{1, 2, 0});
        const Image img = resolve(c, inks);
        CHECK(img.width == 3 && img.height == 2 && img.get(0, 0) == inks.ramps[0][kMidTone] && img.get(1, 1) == inks.ramps[1][2],
              "resolve gives the wrong colours");
        const uint32_t a = inks.ramps[0][kMidTone], b = inks.ramps[1][2];
        CHECK(mix(a, b, 0.0) == a && channel_gap(mix(a, b, 1.0), b) <= 1 && channel_gap(mix(a, a, 0.4), a) <= 1, "mix: the end points are off");
        const double la = rgba_to_oklab(a).L, lb = rgba_to_oklab(b).L, lm = rgba_to_oklab(mix(a, b, 0.5)).L;
        CHECK(std::abs(lm - (la + lb) / 2) < 0.01, "mix: the midpoint is off (%.3f between %.3f and %.3f)", lm, la, lb);
    }
}

TEST_SUITE(tiles_antialias) {
    const Inks inks = two_inks();
    const double l_dark = rgba_to_oklab(inks.colour(kGroundInk)).L, l_light = rgba_to_oklab(inks.colour(kFigureInk)).L;
    for (const Smooth mode : {Smooth::selective, Smooth::full}) {
        SmoothOptions o;
        o.mode = mode;
        const int m = mode == Smooth::selective ? 1 : 2;
        // flat colour, a straight edge, a diagonal and runs of two stay as they are
        {
            Canvas flat(16, 16, kGroundInk, true), straight(16, 16, kGroundInk, true);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 16; ++x) straight.set(x, y, kFigureInk);
            const Canvas cases[] = {flat, straight, staircase(1), staircase(2)};
            for (int k = 0; k < 4; ++k) {
                Image img = resolve(cases[k], inks);
                const Image before = img;
                antialias(img, cases[k], o);
                CHECK(differing(img, before) == 0, "mode %d, case %d: %ld pixels changed where none should", m, k, differing(img, before));
            }
        }
        // runs of four: a few in-between pixels at every step, with colours between the two inks
        {
            const Canvas c = staircase(4);
            Image img = resolve(c, inks);
            const Image before = img;
            antialias(img, c, o);
            int changed = 0, on_figure = 0, out_of_range = 0;
            for (int y = 0; y < c.h; ++y)
                for (int x = 0; x < c.w; ++x) {
                    if (img.get(x, y) == before.get(x, y)) continue;
                    ++changed;
                    on_figure += c.get(x, y).kind == 1;
                    const double l = rgba_to_oklab(img.get(x, y)).L;
                    out_of_range += l < l_dark - 0.005 || l > l_light + 0.005;
                    CHECK((img.get(x, y) >> 24) == 255, "anti-aliasing changed alpha at %d, %d", x, y);
                }
            const int steps = 11;
            CHECK(changed >= steps && changed <= 2 * steps, "mode %d: %d in-between pixels for %d steps", m, changed, steps);
            CHECK(out_of_range == 0, "mode %d: %d in-between colours lie outside the two inks", m, out_of_range);
            CHECK(on_figure == 0, "mode %d: %d in-between pixels on the figure, which should keep its colour", m, on_figure);
            // strength 0 turns it off
            SmoothOptions off = o;
            off.strength = 0;
            Image again = before;
            antialias(again, c, off);
            CHECK(differing(again, before) == 0, "mode %d: strength 0 still changes pixels", m);
        }
        // a line one pixel thick keeps its colour; what softens it falls beside it
        {
            Canvas c(48, 24, kGroundInk, false);
            for (int x = 2; x < 46; ++x) c.set(x, 6 + x / 4, kFigureInk);
            Image img = resolve(c, inks);
            const Image before = img;
            antialias(img, c, o);
            int on_line = 0, beside = 0;
            for (int y = 0; y < c.h; ++y)
                for (int x = 0; x < c.w; ++x)
                    if (img.get(x, y) != before.get(x, y)) (c.get(x, y).kind == 1 ? on_line : beside)++;
            CHECK(on_line == 0, "mode %d: %d pixels of a thin line changed colour", m, on_line);
            CHECK(beside > 0, "mode %d: a stepped thin line got no in-between pixels", m);
        }
    }
    // selective: pixels marked crisp are never touched, and equal kinds have no edge between them
    {
        Canvas c = staircase(4);
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x)
                if (c.get(x, y).kind == 0 && x % 8 < 4) c.set(x, y, Ink{0, kMidTone, kCrisp});
        Image img = resolve(c, inks);
        const Image before = img;
        antialias(img, c);
        int crisp_changed = 0, changed = 0;
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                changed += img.get(x, y) != before.get(x, y);
                crisp_changed += img.get(x, y) != before.get(x, y) && c.get(x, y).kind == kCrisp;
            }
        CHECK(crisp_changed == 0, "selective: %d crisp pixels changed", crisp_changed);
        CHECK(changed > 0, "selective: nothing changed beside the crisp pixels");
        Canvas same = staircase(4);
        for (Ink& i : same.px) i.kind = 0;
        Image flat = resolve(same, inks);
        const Image flat_before = flat;
        antialias(flat, same);
        CHECK(differing(flat, flat_before) == 0, "selective: an edge within one kind was smoothed");
        // ... while full anti-aliasing smooths it, with in-between pixels on both sides
        SmoothOptions full;
        full.mode = Smooth::full;
        antialias(flat, same, full);
        int light_side = 0, dark_side = 0;
        for (int y = 0; y < same.h; ++y)
            for (int x = 0; x < same.w; ++x)
                if (flat.get(x, y) != flat_before.get(x, y)) (same.get(x, y).ramp == 1 ? light_side : dark_side)++;
        CHECK(light_side >= 11 && dark_side >= 11, "full: %d in-between pixels on the light side, %d on the dark side", light_side, dark_side);
    }
    // a picture moved on a torus gives the same result, moved (the sums are exact)
    for (const Smooth mode : {Smooth::selective, Smooth::full}) {
        SmoothOptions o;
        o.mode = mode;
        const int n = 40, dx = 5, dy = 7;
        const Grid blobs = life_like(random_grid(n, n, 0.5, FeatureRng(3, salt("test_antialias"))), life_rule("B5678/S45678"), 8);
        Canvas a(n, n, kGroundInk, true), b(n, n, kGroundInk, true);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (blobs.get(x, y)) {
                    a.set(x, y, kFigureInk);
                    b.set(x + dx, y + dy, kFigureInk);
                }
        Image ia = resolve(a, inks), ib = resolve(b, inks);
        const Image plain = ia;
        antialias(ia, a, o);
        antialias(ib, b, o);
        long diff = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) diff += ia.get(x, y) != ib.get((x + dx) % n, (y + dy) % n);
        CHECK(diff == 0, "mode %d: moving the picture changes %ld anti-aliased pixels", mode == Smooth::selective ? 1 : 2, diff);
        CHECK(differing(ia, plain) > 0, "blobs got no anti-aliasing at all");
        Image again = plain;
        antialias(again, a, o);
        CHECK(differing(again, ia) == 0, "anti-aliasing is not repeatable");
    }
    // no anti-aliasing means no change
    {
        const Canvas c = staircase(4);
        Image img = resolve(c, inks);
        const Image before = img;
        SmoothOptions none;
        none.mode = Smooth::none;
        antialias(img, c, none);
        CHECK(differing(img, before) == 0, "Smooth::none changed the picture");
    }
}

TEST_SUITE(tiles_layout) {
    TorusLayout a(48, 32, 7), b(48, 32, 7), other(48, 32, 8);
    const LifeRule vote = life_rule("B5678/S45678");
    CHECK(a.w() == 48 && a.h() == 32 && a.wrap(), "a torus layout reports the wrong size");
    const Grid blobs = a.blobs(1, vote, 0.5, 8);
    CHECK(blobs.w == 48 && blobs.h == 32 && blobs == b.blobs(1, vote, 0.5, 8), "blobs are not repeatable");
    CHECK(!(blobs == a.blobs(2, vote, 0.5, 8)) && !(blobs == other.blobs(1, vote, 0.5, 8)), "blobs do not depend on key and seed");
    CHECK(count_on(blobs) > 48 * 32 / 5 && count_on(blobs) < 48 * 32 * 4 / 5, "blobs cover %d of %d cells", count_on(blobs), 48 * 32);
    const Grid noise = a.noise(3);
    CHECK(noise == b.noise(3) && !(noise == a.noise(4)), "noise is not repeatable, or does not depend on the key");
    CHECK(std::set<uint8_t>(noise.v.begin(), noise.v.end()).size() > 200, "noise does not use the whole byte");
    TuringParams spots_p;
    spots_p.ratio = 1.4;
    const Grid pattern = a.pattern(5, spots_p);
    CHECK(pattern == a.pattern(5, spots_p, 0.5, 40) && pattern == b.pattern(5, spots_p), "patterns are not repeatable");
    CHECK(count_on(pattern) > 100 && count_on(pattern) < 48 * 32 / 2, "the spot pattern covers %d cells", count_on(pattern));
    // spots: at least min_dist apart on the torus, each with an id of its own, in order of id
    {
        const std::vector<Spot> spots = a.spots(5, 6.0, 3, 3);
        CHECK(spots.size() > 20, "only %zu spots", spots.size());
        int close = 0, unordered = 0;
        std::set<uint64_t> ids;
        for (std::size_t i = 0; i < spots.size(); ++i) {
            ids.insert(spots[i].id);
            unordered += i > 0 && spots[i].id <= spots[i - 1].id;
            CHECK(spots[i].x >= 0 && spots[i].x < 48 && spots[i].y >= 0 && spots[i].y < 32, "a spot lies outside the layout");
            for (std::size_t j = 0; j < i; ++j) {
                int dx = std::abs(spots[i].x - spots[j].x), dy = std::abs(spots[i].y - spots[j].y);
                dx = std::min(dx, 48 - dx);
                dy = std::min(dy, 32 - dy);
                close += dx * dx + dy * dy < 36;
            }
        }
        CHECK(close == 0, "%d pairs of spots are closer than the minimum distance", close);
        CHECK(ids.size() == spots.size() && unordered == 0, "spot ids repeat or are out of order");
        const std::vector<Spot> again = b.spots(5, 6.0, 3, 3);
        bool same = again.size() == spots.size();
        for (std::size_t i = 0; same && i < spots.size(); ++i) same = again[i].x == spots[i].x && again[i].y == spots[i].y && again[i].id == spots[i].id;
        CHECK(same, "spots are not repeatable");
    }
    // stones: every pixel is a stone or a joint, and every stone has an id of its own
    {
        SeedParams sp;
        sp.min_dist = 8;
        sp.max_dist = 11;
        sp.clear = 4;
        const Stones st = a.stones(1, sp, RaceParams{});
        int free_cells = 0, no_id = 0;
        std::set<uint16_t> used;
        for (uint16_t v : st.labels.v) {
            free_cells += v == 0;
            if (Labels::region(v)) {
                used.insert(v);
                no_id += v >= st.id.size();
            }
        }
        CHECK(free_cells == 0 && no_id == 0, "stones: %d free cells, %d cells of a stone without id", free_cells, no_id);
        std::set<uint64_t> ids;
        for (uint16_t v : used) ids.insert(st.id[v]);
        CHECK(used.size() >= 10 && ids.size() == used.size(), "%zu stones share %zu ids", used.size(), ids.size());
        CHECK(st.labels == b.stones(1, sp, RaceParams{}).labels, "stones are not repeatable");
    }
    // box ids: one value per box, the same one a full turn further
    {
        const uint64_t id = a.box_id(1, 16, 8, 15, 7);
        CHECK(id == a.box_id(1, 16 + 48, 8 + 32, 15, 7) && id == a.box_id(1, 16 - 48, 8 - 64, 15, 7), "box ids do not wrap");
        CHECK(id == b.box_id(1, 16, 8, 15, 7) && id != a.box_id(1, 0, 8, 15, 7) && id != a.box_id(2, 16, 8, 15, 7) && id != other.box_id(1, 16, 8, 15, 7),
              "box ids do not depend on box, key and seed");
    }
}

TEST_SUITE(tiles_draw) {
    // depth and relief of a 7 x 7 square piece
    {
        Labels l(16, 16);
        for (auto& v : l.v) v = Labels::kWall;
        for (int y = 4; y < 11; ++y)
            for (int x = 4; x < 11; ++x) l.at(x, y) = 1;
        const Grid d = depth_in_region(l, 3, false);
        CHECK(d.get(0, 0) == 0 && d.get(3, 7) == 0, "depth is not 0 outside the piece");
        CHECK(d.get(4, 4) == 1 && d.get(7, 4) == 1 && d.get(10, 10) == 1 && d.get(4, 9) == 1, "depth is not 1 on the edge");
        CHECK(d.get(5, 5) == 2 && d.get(5, 7) == 2 && d.get(9, 8) == 2, "depth is not 2 next to the edge");
        CHECK(d.get(6, 6) == 3 && d.get(7, 7) == 3 && d.get(8, 8) == 3, "depth is not capped at 3 in the middle");
        const auto tone = [&](int x, int y) { return relief_tone(d, x, y, false); };
        CHECK(tone(4, 4) == 2 && tone(7, 4) == 2 && tone(4, 7) == 2 && tone(5, 5) == 1, "the slope facing the light is not lit in two bands");
        CHECK(tone(10, 10) == -2 && tone(7, 10) == -2 && tone(10, 7) == -2 && tone(9, 9) == -1, "the slope facing away is not shaded in two bands");
        CHECK(tone(7, 7) == 0 && tone(0, 0) == 0 && tone(2, 2) == 0, "the flat top or the ground is not left alone");
        // two pieces side by side do not see each other as one
        Labels two(8, 4);
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 8; ++x) two.at(x, y) = x < 4 ? 1 : 2;
        const Grid d2 = depth_in_region(two, 3, true);
        CHECK(d2.get(3, 1) == 1 && d2.get(4, 1) == 1 && d2.get(1, 1) == 2, "depth ignores the border between two pieces");
    }
    // teeth: single pixels of the higher level reach up one or two pixels, never side by side
    {
        const int w = 64, h = 12;
        Grid level(w, h);
        for (int y = 6; y < h; ++y)
            for (int x = 0; x < w; ++x) level.at(x, y) = 1;
        TorusLayout L(w, h, 3);
        Grid toothed = level;
        teeth_up(toothed, L.noise(1), true);
        int teeth = 0, pairs = 0, tall = 0, floating = 0, elsewhere = 0;
        for (int x = 0; x < w; ++x) {
            teeth += toothed.get(x, 5);
            pairs += toothed.get(x, 5) && toothed.get(x + 1, 5);
            tall += toothed.get(x, 4);
            floating += toothed.get(x, 4) && !toothed.get(x, 5);
            for (int y = 0; y < h; ++y) elsewhere += (y < 4 || y > 5) && toothed.get(x, y) != level.get(x, y);
        }
        CHECK(teeth >= 8 && teeth <= w / 2, "%d teeth along %d pixels", teeth, w);
        CHECK(pairs == 0 && floating == 0 && elsewhere == 0, "teeth: %d side by side, %d floating, %d changes elsewhere", pairs, floating, elsewhere);
        CHECK(tall > 0 && tall < teeth, "%d of %d teeth are two pixels tall", tall, teeth);
    }
    // stamps: flipped or not, clipped at the edge of an open canvas
    {
        const Motif m{3, 2, {"ab.", "..c"}};
        const auto map = [](char ch, Ink under) {
            under.tone = static_cast<uint8_t>(ch - 'a');
            return under;
        };
        Canvas c(8, 8, kGroundInk, false);
        stamp(c, m, 2, 3, false, map);
        CHECK(c.get(2, 3).tone == 0 && c.get(3, 3).tone == 1 && c.get(4, 3).tone == kMidTone && c.get(4, 4).tone == 2 && c.get(2, 4).tone == kMidTone,
              "a stamp is drawn wrongly");
        Canvas f(8, 8, kGroundInk, false);
        stamp(f, m, 2, 3, true, map);
        CHECK(f.get(4, 3).tone == 0 && f.get(3, 3).tone == 1 && f.get(2, 3).tone == kMidTone && f.get(2, 4).tone == 2, "a flipped stamp is drawn wrongly");
        Canvas edge(8, 8, kGroundInk, false);
        stamp(edge, m, 7, 7, false, map);
        int changed = 0;
        for (const Ink& i : edge.px) changed += i.tone != kMidTone;
        CHECK(edge.get(7, 7).tone == 0 && changed == 1, "a stamp is not clipped at the edge");
    }
}

TEST_SUITE(tiles_materials) {
    CHECK(materials().size() == 20 && find_material("cobble") && find_material("cobble")->pieces && !find_material("grass")->pieces &&
              find_material("rock") && find_material("rock")->pieces && find_material("air") && find_material("air")->open &&
              find_material("platform")->open && !find_material("soil")->open && find_material("lava") && find_material("cracked") &&
              find_material("thatch") && find_material("carpet") && !find_material("carpets") && find_material("forest") && find_material("hedge") &&
              find_material("cavern") && find_material("cavern")->pieces,
          "the list of materials is wrong");
    for (const Material& mat : materials()) {
        const Inks inks = mat.inks(Tint{0, 5});
        const bool air = std::string_view(mat.name) == "air";
        for (const int size : {32, 64}) {
            TorusLayout L(size, size, 5), L2(size, size, 5), L3(size, size, 6);
            const Canvas c = mat.draw(L, {});
            CHECK(c.w == size && c.h == size && c.wrap, "%s: the canvas has the wrong shape", mat.name);
            int bad = 0;
            for (std::size_t i = 0; i < c.px.size(); ++i) {
                bad += c.px[i].ramp >= inks.ramps.size() || c.px[i].tone >= kTones;
                const Ink under = c.base_at(i);
                bad += under.ramp >= inks.ramps.size() || under.tone >= kTones || under.kind == kCrisp;
            }
            CHECK(bad == 0, "%s: %d pixels use an ink that does not exist", mat.name, bad);
            CHECK(c.px == mat.draw(L2, {}).px, "%s is not repeatable at %d px", mat.name, size);
            if (!air) CHECK(!(c.px == mat.draw(L3, {}).px), "%s does not depend on the seed", mat.name);
            // The finished picture: opaque, and richer than the old five
            // shades. An open material has pixels without any colour instead;
            // the air has no others.
            const Image img = render(c, inks);
            int clear = 0, partly = 0, tinted = 0;
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x) {
                    const uint32_t px = img.get(x, y);
                    clear += (px >> 24) == 0;
                    partly += (px >> 24) != 0 && (px >> 24) != 255;
                    tinted += (px >> 24) == 0 && px != 0;
                }
            CHECK(tinted == 0, "%s: %d transparent pixels have a colour", mat.name, tinted);
            if (!mat.open) CHECK(clear == 0 && partly == 0, "%s: %d pixels are not opaque", mat.name, clear + partly);
            if (air) CHECK(clear == size * size, "air: %d of %d pixels are clear", clear, size * size);
            if (mat.open && !air) CHECK(clear > size * size / 4 && clear < size * size, "%s: %d of %d pixels are clear", mat.name, clear, size * size);
            // (the field of a rug is woven from three or four yarns)
            const int least = std::string_view(mat.name) == "carpet" ? 3 : 8;
            if (size == 64 && !air) CHECK(count_colors(img) >= least && count_colors(img) < 400, "%s: %d colours", mat.name, count_colors(img));
        }
        // Drawing is local: the layout's content moved gives the same picture, moved. In every frame, if the material moves.
        for (int frame = 0; frame < mat.frames; ++frame) {
            const int w = 64, h = 64, dx = 13 * mat.period_x, dy = 7 * mat.period_y;
            TorusLayout base(w, h, 9), same(w, h, 9);
            MovedLayout moved(same, dx, dy);
            Where where;
            where.frame = frame;
            const Canvas a = mat.draw(base, where), b = mat.draw(moved, where);
            long diff = 0;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) diff += !(a.get(x, y) == b.get(x + dx, y + dy)) || !(a.base(x, y) == b.base(x + dx, y + dy));
            CHECK(diff == 0, "%s, frame %d: moving the layout by %d, %d changes %ld pixels", mat.name, frame, dx, dy, diff);
        }
        // What stands on a material is left out where the material does not
        // show; the ground is drawn all the same. (Grass and the platform
        // are drawn to fit where they end.)
        {
            TorusLayout L(64, 64, 11), L2(64, 64, 11);
            const Grid nowhere(64, 64, 0);
            Where hidden;
            hidden.cover = &nowhere;
            const Canvas all = mat.draw(L, {}), none = mat.draw(L2, hidden);
            long ground = 0, standing = 0;
            for (std::size_t i = 0; i < all.px.size(); ++i) {
                ground += !(all.base_at(i) == none.base_at(i)) && all.px[i].kind != kCrisp;
                standing += none.px[i].kind == kCrisp;
            }
            CHECK(standing == 0, "%s: %ld crisp pixels where the material does not show", mat.name, standing);
            const std::string_view name = mat.name;
            if (name != "grass" && name != "platform") CHECK(ground == 0, "%s: the ground changes in %ld pixels with the cover", mat.name, ground);
        }
    }
    // the two worlds differ in colour, not in drawing
    for (const Material& mat : materials()) {
        const Inks temperate = mat.inks(Tint{0, 5}), coast = mat.inks(Tint{1, 5});
        CHECK(temperate.ramps.size() == coast.ramps.size(), "%s: the worlds have different ramps", mat.name);
        if (temperate.ramps.size() > 1) CHECK(temperate.ramps[1] != coast.ramps[1], "%s: the worlds do not differ in colour", mat.name);
    }
    // the pieces of the cobbles: every pixel belongs to one, and the picture's joints lie between them
    {
        TorusLayout L(64, 64, 5), L2(64, 64, 5);
        const Stones st = cobble_pieces(L);
        const Canvas c = draw_cobble(L2);
        long free_cells = 0, wrong = 0;
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const uint16_t me = st.labels.get(x, y);
                free_cells += !Labels::region(me);
                const bool border = st.labels.get(x + 1, y) != me || st.labels.get(x, y + 1) != me;
                wrong += border && c.get(x, y).kind != 0;
            }
        CHECK(free_cells == 0 && wrong == 0, "cobbles: %ld pixels without a stone, %ld borders that are not joints", free_cells, wrong);
    }
}

TEST_SUITE(tiles_lab) {
    // lava: eight frames loop exactly, and every frame differs from the one before
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL}) {
        const std::vector<Image> frames = lab_lava_frames(seed, 32, 9);
        CHECK(frames.size() == 9 && frames[0].width == 32 && frames[0].height == 32, "lava frames have the wrong shape");
        CHECK(differing(frames[8], frames[0]) == 0, "seed %llu: the lava loop is not exact (%ld pixels)", static_cast<unsigned long long>(seed),
              differing(frames[8], frames[0]));
        for (int f = 1; f < 9; ++f)
            CHECK(differing(frames[static_cast<std::size_t>(f)], frames[static_cast<std::size_t>(f - 1)]) > 0, "seed %llu: lava frame %d equals frame %d",
                  static_cast<unsigned long long>(seed), f, f - 1);
    }
    // pictures of grids and labels
    {
        Grid g(3, 2);
        g.at(1, 0) = 1;
        g.at(2, 1) = 7;
        const Image img = picture(g, {0xFF000000u, 0xFF0000FFu, 0xFF00FF00u});
        CHECK(img.width == 3 && img.height == 2 && img.get(0, 0) == 0xFF000000u && img.get(1, 0) == 0xFF0000FFu && img.get(2, 1) == 0xFF00FF00u,
              "picture of a grid is wrong");
        Labels l(3, 1);
        l.at(0, 0) = 1;
        l.at(1, 0) = Labels::kWall;
        const Image li = picture(l);
        CHECK(li.get(0, 0) != li.get(1, 0) && li.get(2, 0) == 0xFF000000u, "picture of labels is wrong");
    }
}
