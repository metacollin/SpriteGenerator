// Tile generator: the automata lab (see lab.hpp).
#include "spritegen/tiles/lab.hpp"

#include "lab_internal.hpp"

namespace spritegen::tiles {

Image picture(const Grid& g, const std::vector<uint32_t>& colours) {
    Image img;
    img.resize(g.w, g.h);
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) {
            const std::size_t s = g.v[static_cast<std::size_t>(y) * g.w + x];
            img.set(x, y, colours[std::min(s, colours.size() - 1)]);
        }
    return img;
}

Image picture(const Labels& l) {
    Image img;
    img.resize(l.w, l.h);
    for (int y = 0; y < l.h; ++y)
        for (int x = 0; x < l.w; ++x) {
            const uint16_t v = l.v[static_cast<std::size_t>(y) * l.w + x];
            uint32_t col = 0xFF000000u;
            if (v == Labels::kWall) col = lch(0.24, 0.02, 280);
            else if (v != 0) {
                const uint64_t h = mix64(v * 0x9E3779B97F4A7C15ULL);
                col = lch(0.58 + 0.24 * static_cast<double>(h & 255) / 255.0, 0.035, static_cast<double>((h >> 8) % 360));
            }
            img.set(x, y, col);
        }
    return img;
}

namespace labdetail {
namespace {

// ------------------------------------------------------------------ 1D --

void lab_1d(Lab& lab) {
    const int w = 64, rows = 64;
    const auto random2 = row_random(w, 2, lab.rng("lab_1d"));
    std::vector<uint8_t> single(static_cast<std::size_t>(w), 0);
    single[w / 2] = 1;
    struct E {
        int rule;
        const char* start;  // "random", "single" or a motif repeated every 16 cells
        const char* note;
    };
    const E list[] = {
        {30, "random", "chaotic"},        {30, "single", "chaotic"},      {45, "random", "chaotic"},
        {45, "single", "chaotic"},        {86, "random", "30 mirrored"},  {110, "random", "complex"},
        {54, "random", "complex"},        {73, "random", "walls + chaos"}, {18, "random", "nested, random"},
        {22, "1", "nested"},              {90, "single", "nested"},       {90, "1", "nested, additive"},
        {150, "1", "nested, additive"},   {150, "11", "nested, additive"}, {60, "1", "nested, additive"},
        {105, "1", "nested"},             {126, "1", "nested"},           {57, "random", "zigzags"},
        {62, "random", "bands"},          {184, "random", "traffic"},
    };
    for (const E& e : list) {
        const std::string start = e.start;
        const auto first = start == "random" ? random2 : start == "single" ? single : row_periodic(w, 16, e.start);
        const std::string from = start == "random" ? "random start" : start == "single" ? "one cell" : "'" + start + "' every 16";
        lab.add(picture(elementary(e.rule, first, rows), two()), {fmt("rule %.0f", e.rule), e.note, from});
    }
    lab.finish("lab_1d_elementary", "Elementary rules (2 colours, 3 cells): time runs down, the row is a ring of 64", 5, 4);

    const auto random3 = row_random(w, 3, lab.rng("lab_1d", 1));
    struct T {
        int code;
        const char* start;
    };
    const T tot[] = {{777, "1"},    {777, "random"},  {993, "1"},    {993, "12"},   {1635, "random"}, {1635, "1"},  {2049, "random"},
                     {2049, "1"},   {1599, "random"}, {1599, "1"},   {177, "1"},    {912, "1"},       {1041, "1"},  {357, "1"},
                     {420, "1"},    {600, "1"},       {1020, "12"},  {2043, "1"},   {1038, "1"},      {948, "1"}};
    for (const T& e : tot) {
        const std::string start = e.start;
        const auto first = start == "random" ? random3 : row_periodic(w, 16, e.start);
        lab.add(picture(totalistic1d(3, e.code, first, rows), three()),
                {fmt("code %.0f", e.code), "3 colours, totalistic", start == "random" ? "random start" : "'" + start + "' every 16"});
    }
    lab.finish("lab_1d_totalistic", "Three-colour totalistic rules (Wolfram's codes): time runs down", 5, 4);

    struct S {
        const char* name;
        StreakParams p;
    };
    StreakParams grain, fine, drip, braid;
    grain.start = 0.22;
    grain.keep = 0.965;
    grain.wander = 0.07;
    grain.split = 0.012;
    grain.birth = 0.006;
    fine.start = 0.45;
    fine.keep = 0.90;
    fine.wander = 0.03;
    fine.split = 0.02;
    fine.birth = 0.03;
    drip.start = 0.10;
    drip.keep = 0.93;
    drip.wander = 0.0;
    drip.split = 0.0;
    drip.birth = 0.002;
    braid.start = 0.15;
    braid.keep = 0.99;
    braid.wander = 0.45;
    braid.split = 0.0;
    braid.birth = 0.0;
    const S st[] = {{"long grain", grain}, {"fine grain", fine}, {"drips", drip}, {"wandering lines", braid}, {"defaults", StreakParams{}}};
    for (const S& e : st)
        lab.add(picture(streaks(w, rows, e.p, lab.rng("lab_streaks")), two()),
                {e.name, fmt("keep %.3f wander %.2f", e.p.keep, e.p.wander), fmt("split %.3f birth %.3f", e.p.split, e.p.birth)});
    lab.finish("lab_1d_streaks", "Probabilistic streaks: lines that carry on, wander, fork, end and begin", 5, 4);
}

// ------------------------------------------------------------------ 2D --

void lab_2d(Lab& lab) {
    const int n = 64;
    struct E {
        const char* name;
        const char* rule;
        double density;  // random start; below 0: a block of noise in the middle
        int steps;
    };
    const E list[] = {
        {"this repo's rule", "B678/S45678", 0.50, 6},
        {"Vote", "B5678/S45678", 0.50, 12},
        {"Anneal", "B4678/S35678", 0.50, 40},
        {"Anneal, short", "B4678/S35678", 0.50, 8},
        {"Diamoeba", "B35678/S5678", 0.52, 24},
        {"Day & Night", "B3678/S34678", 0.50, 40},
        {"Coral", "B3/S45678", 0.40, 80},
        {"Coral, from a blob", "B3/S45678", -1.0, 120},
        {"Stains", "B3678/S235678", 0.14, 60},
        {"Coagulations", "B378/S235678", 0.10, 40},
        {"Assimilation", "B345/S4567", 0.20, 40},
        {"Holstein", "B35678/S4678", 0.50, 40},
        {"Walled Cities", "B45678/S2345", 0.42, 60},
        {"Maze", "B3/S12345", 0.06, 100},
        {"Maze, from a blob", "B3/S12345", -1.0, 100},
        {"Mazectric", "B3/S1234", 0.06, 100},
        {"Maze with mice", "B37/S12345", 0.06, 100},
        {"Life without Death", "B3/S012345678", 0.035, 60},
        {"Life (for scale)", "B3/S23", 0.35, 120},
        {"2x2", "B36/S125", 0.35, 80},
        {"Long Life", "B345/S5", 0.30, 60},
        {"Amoeba", "B357/S1358", 0.20, 60},
        {"Move", "B368/S245", 0.30, 60},
        {"34 Life", "B34/S34", 0.12, 30},
        {"Plow World", "B378/S012345678", 0.03, 60},
    };
    int k = 0;
    for (const E& e : list) {
        const FeatureRng r = lab.rng("lab_2d", static_cast<uint64_t>(k++));
        Grid g(n, n);
        if (e.density >= 0) g = random_grid(n, n, e.density, r);
        else {
            const Grid noise = random_grid(n, n, 0.5, r);
            for (int y = 24; y < 40; ++y)
                for (int x = 24; x < 40; ++x) g.at(x, y) = noise.get(x, y);
        }
        const LifeRule rule = life_rule(e.rule);
        lab.add(picture(life_like(g, rule, e.steps), two()),
                {e.name, e.rule, fmt("Wolfram code %.0f", wolfram_code(rule)),
                 e.density >= 0 ? fmt("%.0f%% random, %.0f steps", 100 * e.density, e.steps) : fmt("noise block, %.0f steps", e.steps)});
    }
    lab.finish("lab_2d_life", "Outer-totalistic rules (8 neighbours) on a 64 x 64 torus", 5, 4);
}

void lab_waves(Lab& lab) {
    const int n = 64;
    struct E {
        bool gh;
        int states, threshold;
        bool moore;
        int steps;
    };
    const E list[] = {{false, 3, 3, true, 60},  {false, 4, 3, true, 120}, {false, 5, 2, true, 80},   {false, 8, 1, false, 200},
                      {false, 12, 1, false, 400}, {false, 6, 2, true, 200}, {false, 16, 1, true, 300}, {true, 4, 1, false, 60},
                      {true, 6, 1, false, 120},  {true, 8, 2, true, 120},  {true, 5, 2, true, 80},    {true, 10, 3, true, 200}};
    int k = 0;
    for (const E& e : list) {
        const FeatureRng r = lab.rng("lab_waves", static_cast<uint64_t>(k++));
        const Grid start = random_states(n, n, e.states, r);
        const auto run = [&](const Grid& g, int steps) {
            return e.gh ? greenberg_hastings(g, e.states, e.threshold, e.moore, steps) : cyclic(g, e.states, e.threshold, e.moore, steps);
        };
        const Grid g = run(start, e.steps);
        const bool loops = run(g, e.states) == g;
        lab.add(picture(g, wheel(e.states)),
                {e.gh ? "Greenberg-Hastings" : "cyclic", fmt("%.0f states, threshold %.0f", e.states, e.threshold), e.moore ? "8 neighbours" : "4 neighbours",
                 fmt("%.0f steps: ", e.steps) + (loops ? fmt("loops every %.0f", e.states) : "no exact loop")});
    }
    lab.finish("lab_2d_waves", "Cyclic and excitable automata on a 64 x 64 torus, from random states", 4, 4);
}

void lab_turing(Lab& lab) {
    const int n = 64;
    struct E {
        const char* name;
        TuringParams p;
    };
    const auto make = [](double r1, double r2, double ratio, double sx = 1, double sy = 1, double ix = 1, double iy = 1) {
        TuringParams p;
        p.r1 = r1;
        p.r2 = r2;
        p.ratio = ratio;
        p.stretch_x = sx;
        p.stretch_y = sy;
        p.inhibit_x = ix;
        p.inhibit_y = iy;
        return p;
    };
    const E list[] = {
        {"labyrinth", make(2.4, 5.2, 1.0)},
        {"thin labyrinth", make(2.4, 5.2, 1.15)},
        {"spots", make(2.4, 5.2, 1.4)},
        {"sparse spots", make(2.4, 5.2, 1.9)},
        {"holes", make(2.4, 5.2, 0.8)},
        {"fine labyrinth", make(1.5, 3.3, 1.0)},
        {"fine spots", make(1.5, 3.3, 1.5)},
        {"coarse labyrinth", make(3.6, 7.6, 1.0)},
        {"stretched sideways", make(2.0, 4.4, 1.0, 2.2, 1.0)},
        {"stripes, wide inhibitor", make(2.4, 5.0, 1.0, 1, 1, 1.6, 1.0)},
        {"stripes, tall inhibitor", make(2.4, 5.0, 1.0, 1, 1, 1.0, 1.6)},
        {"ripples", make(1.6, 3.6, 1.1, 1.8, 1, 1.0, 1.7)},
        {"dashes", make(1.6, 3.6, 1.5, 2.2, 1, 1.0, 1.0)},
        {"stretched spots", make(2.2, 4.8, 1.5, 1.7, 1.0)},
        {"net", make(2.4, 5.2, 0.72)},
    };
    const Grid start = random_grid(n, n, 0.5, lab.rng("lab_turing"));
    for (const E& e : list) {
        const Grid g = activator_inhibitor(start, e.p, 40);
        const Grid again = activator_inhibitor(g, e.p, 1);
        int flips = 0;
        for (std::size_t i = 0; i < g.v.size(); ++i) flips += g.v[i] != again.v[i];
        lab.add(picture(g, two()),
                {e.name, fmt("r %.1f / %.1f, ratio %.2f", e.p.r1, e.p.r2, e.p.ratio), fmt("reach %.1f x %.1f", e.p.stretch_x, e.p.stretch_y),
                 fmt("inhibitor %.1f x %.1f", e.p.inhibit_x, e.p.inhibit_y), flips ? fmt("%.0f cells still flicker", flips) : "settled"});
    }
    lab.finish("lab_2d_turing", "Young's activator-inhibitor automaton on a 64 x 64 torus, from 50% noise", 5, 4);
}

// -------------------------------------------------------------- growth --

void lab_growth(Lab& lab) {
    const int n = 64;
    struct E {
        const char* name;
        SeedParams s;
        RaceParams r;
    };
    const auto make = [](const char* name, double dmin, double dmax, double sx, int jitter, int step_x, int step_y) {
        E e;
        e.name = name;
        e.s.min_dist = dmin;
        e.s.max_dist = dmax;
        e.s.stretch_x = sx;
        e.s.clear = dmin * 0.5;
        e.r.jitter = jitter;
        e.r.step_x = step_x;
        e.r.step_y = step_y;
        return e;
    };
    const E list[] = {
        make("even stones", 9, 9, 1.0, 400, 1024, 1024),
        make("mixed sizes", 6, 13, 1.0, 400, 1024, 1024),
        make("straight joints", 9, 9, 1.0, 0, 1024, 1024),
        make("wobbly joints", 9, 9, 1.0, 1200, 1024, 1024),
        make("very wobbly", 9, 9, 1.0, 3000, 1024, 1024),
        make("wide stones", 7, 10, 1.8, 400, 570, 1024),
        make("tall stones", 12, 16, 0.55, 400, 1024, 570),
        make("small pebbles", 4, 6, 1.0, 500, 1024, 1024),
        make("boulders", 14, 22, 1.0, 700, 1024, 1024),
        make("slabs", 12, 20, 1.6, 150, 640, 1024),
    };
    int k = 0;
    for (const E& e : list) {
        Labels l(n, n);
        const FeatureRng r = lab.rng("lab_race", static_cast<uint64_t>(k++));
        const int stones = scatter_seeds(l, e.s, 1, r.fork(1)) - 1;
        lab.add(picture(growth_race(l, e.r, r.fork(2))),
                {e.name, fmt("seeds %.0f-%.0f apart, x %.1f", e.s.min_dist, e.s.max_dist, e.s.stretch_x), fmt("jitter %.0f", e.r.jitter),
                 fmt("step cost %.0f / %.0f", e.r.step_x, e.r.step_y), fmt("%.0f stones", stones)});
    }
    lab.finish("lab_growth_race", "Growth race from scattered seeds on a 64 x 64 torus (joints are one cell wide)", 5, 4);

    // Eden growth and aggregation
    {
        const FeatureRng r = lab.rng("lab_eden");
        Grid seeds(n, n);
        FeatureRng place = r.fork(1);
        for (int i = 0; i < 5; ++i) {
            const int x = place.below(n);
            const int y = place.below(n);
            seeds.at(x, y) = 1;
        }
        lab.add(picture(eden(seeds, 500, r.fork(2)), two()), {"Eden growth", "5 seeds, 500 cells"});
        lab.add(picture(eden(seeds, 1500, r.fork(2)), two()), {"Eden growth", "5 seeds, 1500 cells"});
        // Eden growth kept to the joints of a stone layout: moss between stones
        Labels l(n, n);
        SeedParams sp;
        sp.min_dist = 8;
        sp.max_dist = 11;
        scatter_seeds(l, sp, 1, r.fork(3));
        const Labels stones = growth_race(l, RaceParams{}, r.fork(4));
        Grid joints(n, n), near(n, n), moss(n, n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                joints.at(x, y) = stones.get(x, y) == Labels::kWall;
                bool close = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) close = close || stones.get(x + dx, y + dy) == Labels::kWall;
                near.at(x, y) = close;
            }
        FeatureRng start = r.fork(5);
        for (int i = 0; i < 4;) {
            const int x = start.below(n);
            const int y = start.below(n);
            if (!joints.get(x, y)) continue;
            moss.at(x, y) = 1;
            ++i;
        }
        const Grid grown = eden(moss, 260, r.fork(6), true, &near);
        Grid shown(n, n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) shown.at(x, y) = grown.get(x, y) ? 2 : (joints.get(x, y) ? 0 : 1);
        lab.add(picture(shown, {kOff, lch(0.62, 0.02, 80), lch(0.66, 0.14, 135)}), {"Eden growth along joints", "4 seeds, 260 cells", "within 1 cell of a joint"});

        Grid centre(n, n);
        centre.at(n / 2, n / 2) = 1;
        lab.add(picture(dla(centre, 420, r.fork(7)), two()), {"aggregation (DLA)", "1 seed, 420 walkers"});
        Grid top(n, n);
        for (int x = 0; x < n; ++x) top.at(x, 0) = 1;
        lab.add(picture(dla(top, 380, r.fork(8), false, 0, -500), two()), {"aggregation from the top", "walkers drift upward", "roots, hanging growth"});
        Grid dots(n, n);
        FeatureRng place2 = r.fork(9);
        for (int i = 0; i < 6; ++i) {
            const int x = place2.below(n);
            const int y = place2.below(n);
            dots.at(x, y) = 1;
        }
        lab.add(picture(dla(dots, 500, r.fork(10)), two()), {"aggregation (DLA)", "6 seeds, 500 walkers"});
        lab.add(picture(dla(dots, 500, r.fork(10), true, 600, 0), two()), {"aggregation in a current", "6 seeds", "drift to the right"});
    }
    lab.finish("lab_growth_eden", "Eden growth and diffusion-limited aggregation on a 64 x 64 grid", 4, 4);
}

// ----------------------------------------------------------- ornaments --

void lab_ornament(Lab& lab) {
    const auto pile = greys(4);
    lab.add(picture(sandpile_identity(32, 32), pile), {"sandpile identity", "32 x 32"}, 8);
    lab.add(picture(sandpile_identity(64, 64), pile), {"sandpile identity", "64 x 64"});
    lab.add(picture(sandpile_identity(64, 32), pile), {"sandpile identity", "64 x 32"});
    lab.add(picture(sandpile_drop(63, 63, 6000), pile), {"sandpile", "6000 grains", "dropped on the centre"});
    lab.add(picture(sandpile_drop(64, 64, 12000), pile), {"sandpile", "12000 grains", "dropped on the centre"});
    lab.add(picture(rotor_router(64, 64, 2400), {kOff, lch(0.45, 0.08, 30), lch(0.62, 0.09, 70), lch(0.78, 0.08, 100), lch(0.90, 0.05, 110)}),
            {"rotor-router", "aggregation", "2400 particles"});
    struct A {
        const char* rule;
        int steps, ants;
    };
    const A ants[] = {{"RL", 11000, 1}, {"RL", 3000, 4}, {"LLRR", 12000, 4}, {"LLRR", 60000, 1}, {"LRRRRRLLR", 20000, 4},
                      {"RRLLLRLLLRRR", 20000, 4}, {"LLRRRLRLRLLR", 20000, 4}, {"RLLR", 16000, 4}, {"LRRL", 16000, 4}};
    for (const A& a : ants)
        lab.add(picture(ant(64, 64, a.rule, a.steps, a.ants), greys(static_cast<int>(std::string(a.rule).size()))),
                {std::string("ant ") + a.rule, fmt("%.0f steps, %.0f ant(s)", a.steps, a.ants)});
    // symmetric growth from a small seed
    // (The rules with birth on exactly three neighbours, such as Maze and
    // Life without Death, stall within a few steps from a seed that has the
    // square's full symmetry, so they are not on this sheet.)
    struct R {
        const char* name;
        const char* rule;
        int steps;
        int seed;  // 1: one cell, 2: a 2 x 2 block
    };
    const R rules[] = {{"Replicator", "B1357/S1357", 15, 1}, {"Replicator", "B1357/S1357", 30, 2}, {"Fredkin (4 nb)", "B13/S13V", 31, 1},
                       {"Serviettes", "B234/S", 20, 2},      {"Serviettes", "B234/S", 31, 2},      {"H-trees", "B1/S012345678", 30, 1},
                       {"Gnarl", "B1/S1", 27, 1},            {"B1/S01234V", "B1/S01234V", 30, 1},  {"B25/S4", "B25/S4", 30, 2}};
    for (const R& e : rules) {
        Grid g(64, 64);
        if (e.seed == 1) g.at(32, 32) = 1;
        else
            for (int y = 31; y <= 32; ++y)
                for (int x = 31; x <= 32; ++x) g.at(x, y) = 1;
        const LifeRule rule = life_rule(e.rule);
        lab.add(picture(life_like(g, rule, e.steps), two()),
                {e.name, e.rule, fmt("Wolfram code %.0f", wolfram_code(rule)), fmt(e.seed == 1 ? "one cell, %.0f steps" : "2 x 2 block, %.0f steps", e.steps)});
    }
    lab.finish("lab_ornament", "Ornaments: sandpiles, rotor-router, ants and symmetric seeds (64 x 64)", 5, 4);
}

}  // namespace
}  // namespace labdetail

std::vector<LabSheet> automata_lab(uint64_t seed) {
    using namespace labdetail;
    Lab lab;
    lab.seed = seed;
    lab_studies(lab);
    lab_1d(lab);
    lab_2d(lab);
    lab_waves(lab);
    lab_turing(lab);
    lab_growth(lab);
    lab_ornament(lab);
    return std::move(lab.sheets);
}

}  // namespace spritegen::tiles
