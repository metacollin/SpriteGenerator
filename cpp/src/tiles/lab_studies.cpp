// Tile generator: the lab's studies.
//
// The layouts of the raw sheets, drawn the way a material would draw them.
// The drawing rules here are quick ones: enough to show what each automaton
// is good for. Those that convince become materials.
#include <algorithm>

#include "lab_internal.hpp"
#include "spritegen/tiles/draw.hpp"
#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles::labdetail {

namespace {

const int kN = 64;  // every picture is 64 pixels wide

Image shown(const Canvas& c, const Inks& inks) {
    Image img = resolve(c, inks);
    antialias(img, c);
    return img;
}

// the raw automaton on the left, the finished picture on the right
Image beside(const Image& raw, const Image& done) {
    Image out;
    out.resize(raw.width + 4 + done.width, std::max(raw.height, done.height));
    blit(out, raw, 0, 0);
    blit(out, done, raw.width + 4, 0);
    return out;
}

uint8_t add_ramp(Inks& k, double L, double C, double hue, double contrast = 1.0) {
    return static_cast<uint8_t>(k.add(make_ramp(L, C, hue, contrast)));
}

Ink ink(uint8_t ramp, int tone, uint8_t kind = 0) {
    return Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kind};
}

uint64_t piece_hash(uint64_t seed, uint16_t label) { return mix64(seed ^ (label * 0x9E3779B97F4A7C15ULL)); }

const LifeRule kVote = life_rule("B5678/S45678");

// Ground in two tones of one ramp, in broad masses.
Canvas ground(uint8_t ramp, FeatureRng rng, int low = kMidTone - 1, int high = kMidTone, int h = kN) {
    const Grid mass = life_like(random_grid(kN, h, 0.5, rng), kVote, 10);
    Canvas c(kN, h, Ink{}, true);
    for (std::size_t i = 0; i < c.px.size(); ++i) c.px[i] = ink(ramp, mass.v[i] ? high : low);
    return c;
}

// The pieces of the nonzero cells; those of fewer than `min_cells` or more
// than `max_cells` cells are dropped.
Labels big_pieces(const Grid& g, int min_cells, int max_cells = 1 << 30) {
    Labels l = label_pieces(g, true);
    std::vector<int> size(65536, 0);
    for (uint16_t v : l.v) ++size[v];
    for (uint16_t& v : l.v)
        if (v != Labels::kWall && (size[v] < min_cells || size[v] > max_cells)) v = Labels::kWall;
    return l;
}

// A pattern cut into a surface and lit from the top left: the recess lies in
// shadow under its top and left rims, and the surface catches the light where
// it rises again. `cut` goes down with its top-left corner at (x0, y0).
void carve(Canvas& c, const Grid& cut, int x0, int y0, uint8_t ramp, bool wrap_y, int surface = kMidTone) {
    const auto on = [&](int x, int y) { return (wrap_y || (y >= 0 && y < cut.h)) && cut.get(x, y) != 0; };
    for (int y = 0; y < cut.h; ++y)
        for (int x = 0; x < cut.w; ++x) {
            const bool in = on(x, y), rim = on(x, y - 1) != in || on(x - 1, y) != in;
            c.set(x0 + x, y0 + y, ink(ramp, in ? surface - (rim ? 3 : 2) : surface + (rim ? 1 : 0), in ? 0 : 1));
        }
}

// Every piece becomes a raised shape, lit in bands from the top left, in the
// ink that `base` picks for it. The ground to its lower right falls into shadow.
template <class Base>
void raise(Canvas& c, const Labels& l, int cap, Base base, int shadow = 1) {
    const Grid depth = depth_in_region(l, cap, true);
    for (int y = 0; y < l.h; ++y)
        for (int x = 0; x < l.w; ++x) {
            const uint16_t me = l.get(x, y);
            if (Labels::region(me)) {
                const Ink b = base(me);
                c.set(x, y, ink(b.ramp, b.tone + relief_tone(depth, x, y, true), b.kind));
            } else if (Labels::region(l.get(x - 1, y - 1)) || (Labels::region(l.get(x - 1, y)) && Labels::region(l.get(x, y - 1)))) {
                c.tone(x, y, -shadow);
            }
        }
}

// Every piece becomes a flat plate: a lit rim along the top and left, a
// shaded rim along the bottom and right, and a shadow on the ground beyond.
template <class Base>
void plate(Canvas& c, const Labels& l, Base base, int lit = 1, int shade = 1, int shadow = 1) {
    for (int y = 0; y < l.h; ++y)
        for (int x = 0; x < l.w; ++x) {
            const uint16_t me = l.get(x, y);
            if (Labels::region(me)) {
                const Ink b = base(me);
                const bool top_left = l.get(x, y - 1) != me || l.get(x - 1, y) != me;
                const bool bottom_right = l.get(x, y + 1) != me || l.get(x + 1, y) != me;
                c.set(x, y, ink(b.ramp, b.tone + (top_left ? lit : (bottom_right ? -shade : 0)), b.kind));
            } else if (Labels::region(l.get(x - 1, y - 1)) || Labels::region(l.get(x, y - 1))) {
                c.tone(x, y, -shadow);
            }
        }
}

// true where `edge` holds along a level stretch of at least three pixels
template <class Edge>
bool level3(Edge edge, int x, int y) {
    if (!edge(x, y)) return false;
    return (edge(x - 1, y) && edge(x + 1, y)) || (edge(x - 1, y) && edge(x - 2, y)) || (edge(x + 1, y) && edge(x + 2, y));
}

Grid doubled(const Grid& g) {
    Grid out(g.w * 2, g.h * 2);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) out.at(x, y) = g.get(x / 2, y / 2);
    return out;
}

Grid rows_of(const Grid& g, int first, int count) {
    Grid out(g.w, count);
    for (int y = 0; y < count; ++y)
        for (int x = 0; x < g.w; ++x) out.at(x, y) = g.get(x, first + y);
    return out;
}

// --------------------------------------------------- one dimension: built --

// A frieze across a brick wall: eight rows of an elementary rule from a
// periodic start, carved into a stone band between two grooves.
Image study_frieze(const Lab& lab, int rule, const char* start) {
    const Grid rows = elementary(rule, row_periodic(kN, 16, start), 32);
    TorusLayout wall(kN, 32, lab.seed);
    Inks inks = brick_inks(Tint{0, lab.seed});
    const uint8_t stone = add_ramp(inks, 0.76, 0.035, 82);
    Canvas c = draw_brick(wall);
    // a groove, the eight pattern rows, a groove; plain rows between and around them
    Grid band(kN, 15);
    for (int x = 0; x < kN; ++x) {
        band.at(x, 1) = band.at(x, 13) = 1;
        for (int y = 0; y < 8; ++y) band.at(x, 3 + y) = rows.get(x, y);
    }
    carve(c, band, 0, 8, stone, false);
    for (int x = 0; x < kN; ++x) c.tone(x, 22, -1);  // the band's lower edge
    return beside(picture(rows, two()), shown(c, inks));
}

// A woven runner: a three-colour totalistic rule gives the border bands, and
// rule 90 the row of diamonds down the middle.
Image study_runner(const Lab&, int code, const char* start) {
    const Grid rows = totalistic1d(3, code, row_periodic(kN, 16, start), 40);
    std::vector<uint8_t> single(static_cast<std::size_t>(kN), 0);
    for (int x = 8; x < kN; x += 16) single[static_cast<std::size_t>(x)] = 1;
    const Grid gem = elementary(90, single, 8);
    Inks inks;
    const uint8_t red = add_ramp(inks, 0.50, 0.135, 25), gold = add_ramp(inks, 0.77, 0.115, 85), cream = add_ramp(inks, 0.90, 0.035, 92),
                  navy = add_ramp(inks, 0.36, 0.065, 262);
    const int h = 40;
    Canvas c(kN, h, ink(red, kMidTone), true);
    const auto wool = [&](int state) { return state == 0 ? ink(red, kMidTone) : (state == 1 ? ink(gold, kMidTone) : ink(cream, kMidTone)); };
    for (int x = 0; x < kN; ++x) {
        for (int y : {0, 11, 28, 39}) c.set(x, y, ink(navy, kMidTone));
        for (int y : {1, 10, 29, 38}) c.set(x, y, ink(cream, kMidTone));
        for (int r = 0; r < 8; ++r) {
            c.set(x, 2 + r, wool(rows.get(x, r)));
            c.set(x, 37 - r, wool(rows.get(x, r)));  // the lower band mirrors the upper one
            if (gem.get(x, r)) {
                c.set(x, 12 + r, ink(gold, kMidTone));
                c.set(x, 27 - r, ink(gold, kMidTone));
            }
        }
    }
    return beside(picture(rows_of(rows, 0, h), three()), shown(c, inks));
}

// A tiled roof: one roof tile per cell of the space-time diagram, darker
// where the cell is on. Every tile overlaps the one below it.
Image study_roof_tiles(const Lab& lab, int rule) {
    const int cell = 4, n = kN / cell;
    const Grid all = elementary(rule, row_random(n, 2, lab.rng("study_roof", static_cast<uint64_t>(rule))), n + 40);
    const Grid rows = rows_of(all, 40, n);
    Inks inks;
    const uint8_t clay = add_ramp(inks, 0.64, 0.115, 44), weathered = add_ramp(inks, 0.53, 0.085, 30);
    Canvas c(kN, kN, ink(clay, kMidTone), true);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            const int lx = x % cell, ly = y % cell;
            const uint8_t ramp = rows.get(x / cell, y / cell) ? weathered : clay;
            int tone = kMidTone;
            if (ly == 0) tone = 3;                          // in the shadow of the tile above
            else if (ly == cell - 1) tone = lx == cell - 1 ? 5 : 6;  // the lit lower lip
            else if (lx == 0) tone = 6;                     // the barrel's lit side
            else if (lx == cell - 1) tone = 4;
            c.set(x, y, ink(ramp, tone, 1));
        }
    return beside(upscale(picture(rows, two()), cell), shown(c, inks));
}

// Thatch in courses of eight rows. Within a course time runs upward, so the
// clear triangles that start in its first row open at the lower edge: the
// notches of a ragged edge. Streaks give the straws.
Image study_thatch(const Lab& lab, int rule) {
    const int course = 8;
    const Grid all = elementary(rule, row_random(kN, 2, lab.rng("study_thatch", static_cast<uint64_t>(rule))), kN + 40);
    const Grid rows = rows_of(all, 40, kN);
    StreakParams straw_lines;
    straw_lines.start = 0.30;
    straw_lines.keep = 0.90;
    straw_lines.wander = 0.03;
    straw_lines.split = 0.0;
    straw_lines.birth = 0.035;
    const Grid fibre = streaks(kN, kN, straw_lines, lab.rng("study_thatch", 1000));
    Inks inks;
    const uint8_t straw = add_ramp(inks, 0.74, 0.095, 82), dark = add_ramp(inks, 0.42, 0.055, 62);
    Canvas c(kN, kN, ink(straw, kMidTone), true);
    Grid raw(kN, kN);
    for (int k = 0; k < kN / course; ++k) {
        Grid notch(kN, course);
        for (int j = course - 1; j >= 0; --j)
            for (int x = 0; x < kN; ++x) {
                const bool clear = rows.get(x, k * course + (course - 1 - j)) == 0;
                raw.at(x, k * course + j) = !clear;
                notch.at(x, j) = clear && j >= course - 3 && (j == course - 1 || notch.get(x, j + 1));
            }
        for (int j = 0; j < course; ++j)
            for (int x = 0; x < kN; ++x) {
                const int y = k * course + j;
                if (notch.get(x, j)) {
                    c.set(x, y, ink(dark, j == course - 1 ? 3 : 4));
                    continue;
                }
                // in the shadow of the course above at its top, lit at its thick lower edge
                int tone = j == 0 ? 3 : (j == 1 ? 4 : (j >= course - 2 ? 6 : 5));
                if (fibre.get(x, y) && j > 0) tone -= 1;
                c.set(x, y, ink(straw, tone, 1));
            }
    }
    return beside(picture(raw, two()), shown(c, inks));
}

// Floorboards: the streak automaton, lying on its side, draws the grain.
Image study_planks(const Lab& lab) {
    StreakParams grain;
    grain.start = 0.24;
    grain.keep = 0.965;
    grain.wander = 0.07;
    grain.split = 0.012;
    grain.birth = 0.006;
    const Grid lines = streaks(kN, kN, grain, lab.rng("study_planks"));
    const Grid along = transposed(lines);
    Inks inks;
    const uint8_t gap = add_ramp(inks, 0.30, 0.04, 40);
    const uint8_t wood[3] = {add_ramp(inks, 0.62, 0.085, 62), add_ramp(inks, 0.57, 0.080, 54), add_ramp(inks, 0.67, 0.090, 70)};
    const int bh = 8, bl = 32;  // a board with its gap
    Canvas c(kN, kN, ink(gap, 2), true);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            const int row = y / bh, ly = y % bh;
            const uint64_t hr = piece_hash(lab.seed, static_cast<uint16_t>(row + 1));
            const int xs = x + static_cast<int>(hr % 4) * 8;
            const int lx = xs % bl, board = row * 8 + (xs / bl) % 2;
            if (ly == bh - 1) continue;  // the gap under the board
            if (lx == bl - 1) {
                c.set(x, y, ink(gap, 3));  // the joint at the board's end
                continue;
            }
            const uint64_t hb = piece_hash(lab.seed ^ 0xB0A2D, static_cast<uint16_t>(board + 1));
            int tone = kMidTone + (ly == 0 ? 1 : (ly == bh - 2 ? -1 : 0));
            if (ly > 0 && ly < bh - 2 && along.get(x + static_cast<int>(hb >> 20) % kN, y)) tone -= 1;
            Ink p = ink(wood[hb % 3], tone, 1);
            // a nail at each end
            if ((lx == 1 || lx == bl - 3) && ly == 3) p = ink(gap, 3, kCrisp);
            else if ((lx == 1 || lx == bl - 3) && ly == 4) p.tone = static_cast<uint8_t>(p.tone + 1);
            c.set(x, y, p);
        }
    return beside(picture(lines, two()), shown(c, inks));
}

// ------------------------------------------------ two dimensions: built --

// A labyrinth in relief: the Maze rule on a half-size grid, cut into stone.
Image study_labyrinth(const Lab& lab, const char* rule) {
    const Grid maze = life_like(random_grid(kN / 2, kN / 2, 0.06, lab.rng("study_labyrinth")), life_rule(rule), 120);
    Inks inks;
    const uint8_t stone = add_ramp(inks, 0.70, 0.030, 85);
    Canvas c(kN, kN, ink(stone, kMidTone), true);
    Grid cut = doubled(maze);
    for (auto& v : cut.v) v = !v;  // the paths are cut, the walls stand
    carve(c, cut, 0, 0, stone, true);
    return beside(picture(doubled(maze), two()), shown(c, inks));
}

// Cracks in a slab: diffusion-limited aggregation from one point.
Image study_cracks(const Lab& lab) {
    Grid seed(kN, kN);
    seed.at(kN / 2, kN / 2) = 1;
    const Grid tree = dla(seed, 300, lab.rng("study_cracks"));
    Inks inks;
    const uint8_t stone = add_ramp(inks, 0.66, 0.022, 250);
    Canvas c = ground(stone, lab.rng("study_cracks", 1));
    const Canvas flat = c;
    carve(c, tree, 0, 0, stone, true);
    // keep the ground's tone masses away from the cracks
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x)
            if (!tree.get(x, y) && !tree.get(x, y - 1) && !tree.get(x - 1, y)) c.set(x, y, flat.get(x, y));
    return beside(picture(tree, two()), shown(c, inks));
}

// Flagstones: a growth race with wide seeds and nearly straight joints.
Image study_flagstones(const Lab& lab) {
    Labels seeds(kN, kN);
    SeedParams sp;
    sp.min_dist = 11;
    sp.max_dist = 17;
    sp.clear = 5;
    sp.stretch_x = 1.5;
    RaceParams rp;
    rp.jitter = 120;
    rp.step_x = 680;
    const FeatureRng r = lab.rng("study_flagstones");
    scatter_seeds(seeds, sp, 1, r.fork(1));
    const Labels l = growth_race(seeds, rp, r.fork(2));
    Inks inks;
    const uint8_t joint = add_ramp(inks, 0.44, 0.03, 60), warm = add_ramp(inks, 0.72, 0.035, 80), cool = add_ramp(inks, 0.68, 0.02, 250),
                  rose = add_ramp(inks, 0.69, 0.04, 40);
    Canvas c(kN, kN, ink(joint, 2), true);
    plate(c, l, [&](uint16_t me) {
        const uint64_t h = piece_hash(lab.seed, me);
        return ink(h % 10 < 5 ? warm : (h % 10 < 8 ? cool : rose), kMidTone + static_cast<int>((h >> 8) % 3) - 1, 1);
    }, 1, 1, 0);
    return beside(picture(l), shown(c, inks));
}

// A glazed floor tile: the identity of the sandpile group, one colour per
// number of grains, with grout around it.
Image study_sandpile_floor(const Lab&) {
    const Grid id = sandpile_identity(31, 31);
    Inks inks;
    const uint8_t grout = add_ramp(inks, 0.46, 0.02, 70), blue = add_ramp(inks, 0.50, 0.105, 248), cream = add_ramp(inks, 0.90, 0.04, 92),
                  clay = add_ramp(inks, 0.64, 0.115, 48);
    Canvas c(kN, kN, ink(grout, 3), true);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            const int lx = x % 32, ly = y % 32;
            if (lx == 31 || ly == 31) continue;
            const int grains = id.get(lx, ly);
            c.set(x, y, grains == 3 ? ink(cream, 5) : (grains == 2 ? ink(blue, 5) : (grains == 1 ? ink(blue, 3) : ink(clay, 5))));
        }
    Grid raw(kN, kN);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) raw.at(x, y) = (x % 32 == 31 || y % 32 == 31) ? 0 : id.get(x % 32, y % 32);
    return beside(picture(raw, greys(4)), shown(c, inks));
}

// A carpet: a rule that copies its seed, grown from a block in the middle.
Image study_carpet(const Lab&, const char* rule, int steps) {
    Grid g(kN, kN);
    for (int y = 31; y <= 32; ++y)
        for (int x = 31; x <= 32; ++x) g.at(x, y) = 1;
    const Grid grown = life_like(g, life_rule(rule), steps);
    Inks inks;
    const uint8_t red = add_ramp(inks, 0.48, 0.13, 22), gold = add_ramp(inks, 0.77, 0.115, 85), cream = add_ramp(inks, 0.90, 0.035, 92),
                  navy = add_ramp(inks, 0.34, 0.065, 262);
    Canvas c(kN, kN, ink(red, kMidTone), true);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            const int edge = std::min(std::min(x, kN - 1 - x), std::min(y, kN - 1 - y));
            if (edge == 0 || edge == 3) c.set(x, y, ink(navy, kMidTone));
            else if (edge == 1 || edge == 2) c.set(x, y, ink(cream, kMidTone));
            else if (grown.get(x, y)) c.set(x, y, ink(gold, kMidTone));
        }
    return beside(picture(grown, two()), shown(c, inks));
}

// A mosaic medallion: four ants that start in a pinwheel.
Image study_mosaic(const Lab&, const char* rule, int steps) {
    const Grid g = ant(kN, kN, rule, steps, 4);
    const int states = static_cast<int>(std::string(rule).size());
    Inks inks;
    const uint8_t cream = add_ramp(inks, 0.88, 0.04, 90), clay = add_ramp(inks, 0.62, 0.11, 45), blue = add_ramp(inks, 0.52, 0.09, 245),
                  green = add_ramp(inks, 0.58, 0.08, 160);
    Canvas c(kN, kN, ink(cream, kMidTone), true);
    const Ink tess[6] = {ink(cream, 5), ink(clay, 5), ink(blue, 5), ink(green, 5), ink(clay, 3), ink(blue, 3)};
    for (std::size_t i = 0; i < c.px.size(); ++i) c.px[i] = tess[g.v[i] % 6];
    return beside(picture(g, greys(states)), shown(c, inks));
}

// ---------------------------------------------- two dimensions: natural --

// The three hero materials, next to the layouts they are drawn from.
Image study_grass(const Lab& lab) {
    TorusLayout L(kN, kN, lab.seed);
    const Grid a = L.blobs(1, kVote, 0.5, 10), b = L.blobs(2, kVote, 0.5, 10);
    Grid level(kN, kN);
    for (std::size_t i = 0; i < level.v.size(); ++i) level.v[i] = static_cast<uint8_t>(a.v[i] + b.v[i]);
    return beside(picture(level, three()), shown(draw_grass(L), grass_inks(Tint{0, lab.seed})));
}

Image study_cobble(const Lab& lab) {
    TorusLayout L(kN, kN, lab.seed);
    SeedParams sp;
    sp.min_dist = 8.0;
    sp.max_dist = 11.5;
    sp.clear = 4.0;
    RaceParams rp;
    rp.jitter = 500;
    return beside(picture(L.stones(1, sp, rp).labels), shown(draw_cobble(L), cobble_inks(Tint{0, lab.seed})));
}

Image study_water(const Lab& lab) {
    TorusLayout L(kN, kN, lab.seed);
    TuringParams swell, dashes;
    swell.r1 = 2.0;
    swell.r2 = 4.4;
    swell.ratio = 1.25;
    swell.stretch_x = 3.0;
    dashes.r1 = 1.6;
    dashes.r2 = 3.6;
    dashes.ratio = 1.5;
    dashes.stretch_x = 2.4;
    const Grid lens = L.pattern(1, swell), dash = L.pattern(2, dashes);
    Grid both(kN, kN);
    for (std::size_t i = 0; i < both.v.size(); ++i) both.v[i] = static_cast<uint8_t>(dash.v[i] ? 2 : lens.v[i]);
    return beside(picture(both, three()), shown(draw_water(L), water_inks(Tint{0, lab.seed})));
}

// Sand ripples: stripes of the activator-inhibitor automaton. Only their
// edges are drawn: a light crest line and a shadow line under each stripe.
Image study_ripples(const Lab& lab) {
    TuringParams p;
    p.r1 = 1.6;
    p.r2 = 3.6;
    p.ratio = 1.1;
    p.stretch_x = 1.8;
    p.inhibit_y = 1.7;
    const Grid g = activator_inhibitor(random_grid(kN, kN, 0.5, lab.rng("study_ripples")), p, 40);
    Inks inks;
    const uint8_t sand = add_ramp(inks, 0.86, 0.070, 86);
    Canvas c = ground(sand, lab.rng("study_ripples", 1), kMidTone, kMidTone);
    const auto crest = [&](int x, int y) { return g.get(x, y) && !g.get(x, y - 1); };
    const auto foot = [&](int x, int y) { return !g.get(x, y) && g.get(x, y - 1); };
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            if (level3(crest, x, y)) c.set(x, y, ink(sand, kMidTone + 1, 1));
            else if (level3(foot, x, y)) c.set(x, y, ink(sand, kMidTone - 1, 1));
        }
    return beside(picture(g, two()), shown(c, inks));
}

// A pebble bed: the spots of the activator-inhibitor automaton, each one a
// stone with its own tint.
Image study_pebbles(const Lab& lab) {
    TuringParams p;
    p.r1 = 3.0;
    p.r2 = 6.4;
    p.ratio = 1.4;
    const Grid g = activator_inhibitor(random_grid(kN, kN, 0.5, lab.rng("study_pebbles")), p, 40);
    const Labels l = big_pieces(g, 6);
    Inks inks;
    const uint8_t sand = add_ramp(inks, 0.80, 0.065, 82), cool = add_ramp(inks, 0.67, 0.02, 250), warm = add_ramp(inks, 0.70, 0.035, 75),
                  dark = add_ramp(inks, 0.56, 0.03, 280);
    Canvas c = ground(sand, lab.rng("study_pebbles", 1));
    raise(c, l, 3, [&](uint16_t me) {
        const uint64_t h = piece_hash(lab.seed, me);
        return ink(h % 10 < 4 ? cool : (h % 10 < 8 ? warm : dark), kMidTone + static_cast<int>((h >> 8) % 3) - 1, 1);
    });
    return beside(picture(g, two()), shown(c, inks));
}

// Lily pads: sparse spots of the same automaton, laid on the water.
Image study_lily_pads(const Lab& lab) {
    TuringParams p;
    p.r1 = 2.6;
    p.r2 = 5.72;
    p.ratio = 1.7;
    const Grid g = activator_inhibitor(random_grid(kN, kN, 0.5, lab.rng("study_lily")), p, 40);
    Labels l = big_pieces(g, 8, 40);  // round ones only
    // a notch at the top of every pad
    std::vector<bool> seen(65536, false);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            const uint16_t me = l.get(x, y);
            if (!Labels::region(me) || seen[me]) continue;
            seen[me] = true;
            if (l.get(x + 1, y) == me) {
                l.at(x + 1, y) = Labels::kWall;
                if (l.get(x + 1, y + 1) == me) l.at(x + 1, y + 1) = Labels::kWall;
            }
        }
    TorusLayout L(kN, kN, lab.seed);
    Inks inks = water_inks(Tint{0, lab.seed});
    const uint8_t pad = add_ramp(inks, 0.66, 0.130, 138), pale = add_ramp(inks, 0.72, 0.125, 128);
    Canvas c = draw_water(L);
    plate(c, l, [&](uint16_t me) { return ink(piece_hash(lab.seed, me) % 3 ? pad : pale, kMidTone, 3); });
    return beside(picture(g, two()), shown(c, inks));
}

// Lichen on rock: Coral, grown from a few seeds of noise.
Image study_lichen(const Lab& lab, const char* rule, int steps) {
    Grid g(kN, kN);
    FeatureRng place = lab.rng("study_lichen");
    const Grid noise = random_grid(kN, kN, 0.7, lab.rng("study_lichen", 1));
    for (int k = 0; k < 4; ++k) {
        const int x0 = place.below(kN);
        const int y0 = place.below(kN);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) g.at(x0 + x, y0 + y) = noise.get(x0 + x, y0 + y);
    }
    const Grid grown = life_like(g, life_rule(rule), steps);
    Inks inks;
    const uint8_t rock = add_ramp(inks, 0.58, 0.020, 255), lichen = add_ramp(inks, 0.80, 0.085, 112);
    Canvas c = ground(rock, lab.rng("study_lichen", 2));
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            if (!grown.get(x, y)) continue;
            c.set(x, y, ink(lichen, kMidTone + (!grown.get(x, y - 1) ? 1 : (!grown.get(x, y + 1) ? -1 : 0)), kCrisp));
        }
    return beside(picture(grown, two()), shown(c, inks));
}

// One ground over another: `g` says where the upper one lies. Its rim is lit
// along the top and left and shaded along the bottom and right, and it casts
// a shadow on the ground below.
Image study_cover(const Lab& lab, const char* name, const Grid& g, uint8_t over, uint8_t under, Inks inks, int min_cells) {
    const Labels l = big_pieces(g, min_cells);
    Canvas c = ground(under, lab.rng(name, 1));
    plate(c, l, [&](uint16_t) { return ink(over, kMidTone + 1, 1); }, 1, 2, 1);
    return beside(picture(g, two()), shown(c, inks));
}

// Moss in the joints of the cobbles: Eden growth kept close to the joints.
Image study_moss(const Lab& lab) {
    TorusLayout L(kN, kN, lab.seed);
    Inks inks = cobble_inks(Tint{0, lab.seed});
    const uint8_t moss = add_ramp(inks, 0.62, 0.125, 132);
    Canvas c = draw_cobble(L);
    Grid joints(kN, kN), near(kN, kN), start(kN, kN);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) joints.at(x, y) = c.get(x, y).kind == 0;
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            bool close = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) close = close || joints.get(x + dx, y + dy);
            near.at(x, y) = close;
        }
    FeatureRng place = lab.rng("study_moss");
    for (int i = 0; i < 5;) {
        const int x = place.below(kN);
        const int y = place.below(kN);
        if (!joints.get(x, y)) continue;
        start.at(x, y) = 1;
        ++i;
    }
    const Grid grown = eden(start, 330, lab.rng("study_moss", 1), true, &near);
    Grid raw(kN, kN);
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            raw.at(x, y) = grown.get(x, y) ? 2 : (joints.get(x, y) ? 0 : 1);
            if (!grown.get(x, y)) continue;
            const bool top_left = !grown.get(x, y - 1) || !grown.get(x - 1, y);
            const bool bottom_right = !grown.get(x, y + 1) || !grown.get(x + 1, y);
            c.set(x, y, ink(moss, kMidTone + (top_left ? 1 : (bottom_right ? -1 : 0)), kCrisp));
        }
    return beside(picture(raw, {kOff, lch(0.62, 0.02, 80), lch(0.66, 0.14, 135)}), shown(c, inks));
}

// Roots under the turf, seen from the side: aggregation from the top edge,
// with walkers that drift upward.
Image study_roots(const Lab& lab) {
    Grid top(kN, kN);
    for (int x = 0; x < kN; ++x) top.at(x, 3) = 1;
    const Grid tree = dla(top, 520, lab.rng("study_roots"), false, 0, -500);
    Inks inks;
    const uint8_t soil = add_ramp(inks, 0.47, 0.055, 52), root = add_ramp(inks, 0.72, 0.070, 72), turf = add_ramp(inks, 0.64, 0.150, 136);
    Canvas c = ground(soil, lab.rng("study_roots", 1));
    c.wrap = false;
    for (int y = 0; y < kN; ++y)
        for (int x = 0; x < kN; ++x) {
            if (y < 3) c.set(x, y, ink(turf, y == 0 ? 6 : 5, 2));
            else if (y == 3) c.set(x, y, ink(turf, 3, 2));
            else if (tree.get(x, y)) c.set(x, y, ink(root, kMidTone, kCrisp));
            else if (tree.open(x - 1, y) || tree.open(x, y - 1)) c.tone(x, y, -1);
        }
    return beside(picture(tree, two()), shown(c, inks));
}

// Cracked earth: a growth race with very wobbly joints; the plates lie flat.
Image study_cracked_earth(const Lab& lab) {
    Labels seeds(kN, kN);
    SeedParams sp;
    sp.min_dist = 8;
    sp.max_dist = 13;
    sp.clear = 4;
    RaceParams rp;
    rp.jitter = 2200;
    const FeatureRng r = lab.rng("study_earth");
    scatter_seeds(seeds, sp, 1, r.fork(1));
    const Labels l = growth_race(seeds, rp, r.fork(2));
    Inks inks;
    const uint8_t earth = add_ramp(inks, 0.66, 0.065, 62), pale = add_ramp(inks, 0.70, 0.060, 70);
    Canvas c(kN, kN, ink(earth, 1), true);
    plate(c, l, [&](uint16_t me) {
        const uint64_t h = piece_hash(lab.seed, me);
        return ink(h % 3 ? earth : pale, kMidTone + static_cast<int>((h >> 8) % 2), 1);
    }, 1, 1, 0);
    return beside(picture(l), shown(c, inks));
}

// Lava: a cyclic automaton. A cell flares up and then cools through its
// states, so every frame is the one before it, one step cooler.
Canvas lava_canvas(const Grid& g, int states, uint8_t glow, uint8_t crust) {
    Canvas c(g.w, g.h, Ink{}, true);
    for (std::size_t i = 0; i < c.px.size(); ++i) {
        // state 0 has just flared up; it cools in three steps, and the rest is crust
        const int age = g.v[i] * 8 / states;
        static const int kGlowTone[3] = {8, 6, 4};
        c.px[i] = age < 3 ? ink(glow, kGlowTone[age], 1) : ink(crust, age < 5 ? 5 : 4, 0);
    }
    return c;
}

const int kLavaStates = 8;

Grid lava_grid(uint64_t seed, int size, int frame) {
    const FeatureRng r(seed, salt("study_lava"));
    Grid g = cyclic(random_states(size, size, kLavaStates, r), kLavaStates, 1, false, 200);
    // carry on until every cell is caught up in a wave: from then on the picture repeats
    for (int tries = 0; tries < 64 && !(cyclic(g, kLavaStates, 1, false, kLavaStates) == g); ++tries)
        g = cyclic(g, kLavaStates, 1, false, 16);
    return cyclic(g, kLavaStates, 1, false, frame);
}

Image lava_frame(uint64_t seed, int size, int frame) {
    Inks inks;
    const uint8_t glow = add_ramp(inks, 0.70, 0.185, 52), crust = add_ramp(inks, 0.34, 0.045, 25);
    return shown(lava_canvas(lava_grid(seed, size, frame), kLavaStates, glow, crust), inks);
}

}  // namespace

void lab_studies(Lab& lab) {
    // ---- natural materials
    lab.add(study_grass(lab), {"grass", "Vote B5678/S45678, two fields", "three tone masses, toothed edges"});
    lab.add(study_water(lab), {"water", "activator-inhibitor, twice", "swell lenses and ripple crests"});
    lab.add(study_cobble(lab), {"cobbles", "growth race from seeds", "banded relief, own tint per stone"});
    lab.add(study_moss(lab), {"moss in the joints", "Eden growth near joints", "on top of the cobbles"});
    lab.add(study_pebbles(lab), {"pebble bed", "activator-inhibitor: spots", "every spot a lit stone"});
    lab.add(study_ripples(lab), {"sand ripples", "activator-inhibitor: stripes", "crest and shadow lines only"});
    lab.add(study_lily_pads(lab), {"lily pads", "activator-inhibitor: sparse spots", "plates on the water"});
    lab.add(study_cracked_earth(lab), {"cracked earth", "growth race, wobbly joints", "flat plates"});
    {
        Inks inks;
        const uint8_t snow = add_ramp(inks, 0.90, 0.025, 240), earth = add_ramp(inks, 0.50, 0.050, 58);
        const Grid g = life_like(random_grid(kN, kN, 0.47, lab.rng("study_snow")), life_rule("B4678/S35678"), 30);
        lab.add(study_cover(lab, "study_snow", g, snow, earth, inks, 6), {"snow patches", "Anneal B4678/S35678", "lit and shaded rims"});
    }
    {
        Inks inks;
        const uint8_t ice = add_ramp(inks, 0.88, 0.035, 215), sea = add_ramp(inks, 0.56, 0.105, 240);
        const Grid g = life_like(random_grid(kN, kN, 0.50, lab.rng("study_ice")), life_rule("B35678/S5678"), 24);
        lab.add(study_cover(lab, "study_ice", g, ice, sea, inks, 6), {"ice floes", "Diamoeba B35678/S5678", "angular edges"});
    }
    lab.add(study_lichen(lab, "B3/S45678", 60), {"lichen", "Coral B3/S45678", "grown from four seeds of noise"});
    lab.add(study_roots(lab), {"roots under turf (side view)", "aggregation (DLA)", "walkers drift upward"});
    lab.add(beside(picture(lava_grid(lab.seed, kN, 0), wheel(kLavaStates)), lava_frame(lab.seed, kN, 0)),
            {"lava", "cyclic, 8 states, 4 neighbours", "8 frames, loops exactly"});
    lab.finish("lab_studies_natural", "Studies: the automaton (left) and the same layout drawn as a material (right)", 4, 3);

    // ---- built materials
    lab.add(study_frieze(lab, 90, "1"), {"frieze on a wall", "rule 90, a cell every 16", "carved, lit from the top left"});
    lab.add(study_frieze(lab, 150, "1"), {"frieze on a wall", "rule 150, a cell every 16", ""});
    lab.add(study_frieze(lab, 126, "1"), {"frieze on a wall", "rule 126, a cell every 16", ""});
    lab.add(study_frieze(lab, 105, "1"), {"frieze on a wall", "rule 105, a cell every 16", ""});
    lab.add(study_runner(lab, 600, "1"), {"woven runner", "3-colour code 600; rule 90", "bands mirrored, diamonds between"});
    lab.add(study_runner(lab, 357, "1"), {"woven runner", "3-colour code 357; rule 90", ""});
    lab.add(study_runner(lab, 2049, "1"), {"woven runner", "3-colour code 2049; rule 90", ""});
    lab.add(study_runner(lab, 912, "1"), {"woven runner", "3-colour code 912; rule 90", ""});
    lab.add(study_roof_tiles(lab, 30), {"tiled roof", "rule 30, one tile per cell", "weathered tiles where a cell is on"});
    lab.add(study_roof_tiles(lab, 110), {"tiled roof", "rule 110, one tile per cell", ""});
    lab.add(study_thatch(lab, 30), {"thatch", "rule 30 per course, time upward", "triangles notch the lower edge"});
    lab.add(study_planks(lab), {"floorboards", "probabilistic streaks", "grain along each board"});
    lab.add(study_flagstones(lab), {"flagstones", "growth race, straight joints", "flat plates, wide seeds"});
    lab.add(study_labyrinth(lab, "B3/S12345"), {"labyrinth in relief", "Maze B3/S12345, 2 px cells", "paths cut into stone"});
    lab.add(study_cracks(lab), {"cracked slab", "aggregation (DLA)", "one seed, 300 walkers"});
    lab.add(study_sandpile_floor(lab), {"glazed floor tiles", "sandpile identity, 31 x 31", "one colour per grain count"});
    lab.add(study_carpet(lab, "B1357/S1357", 30), {"carpet", "Replicator B1357/S1357", "2 x 2 seed, 30 steps"});
    lab.add(study_carpet(lab, "B1/S01234V", 28), {"carpet", "B1/S01234 (4 neighbours)", "2 x 2 seed, 28 steps"});
    lab.add(study_mosaic(lab, "LRRL", 16000), {"mosaic", "4 ants, rule LRRL", "16000 steps"});
    lab.finish("lab_studies_built", "Studies: the automaton (left) and the same layout drawn as a material (right)", 4, 3);
}

}  // namespace spritegen::tiles::labdetail

namespace spritegen::tiles {

std::vector<Image> lab_lava_frames(uint64_t seed, int size, int count) {
    std::vector<Image> frames;
    for (int f = 0; f < count; ++f) frames.push_back(labdetail::lava_frame(seed, size, f));
    return frames;
}

}  // namespace spritegen::tiles
