// Automata toolbox checks: known results of the classic rules, wrap-around,
// fixed cells, and the invariants of the growth processes.
#include <algorithm>
#include <cstdlib>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles/automata.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

std::vector<uint8_t> one_cell(int w) {
    std::vector<uint8_t> row(static_cast<std::size_t>(w), 0);
    row[static_cast<std::size_t>(w / 2)] = 1;
    return row;
}

std::vector<uint8_t> random_row(int w, int colours, uint64_t key) {
    FeatureRng r(key, salt("test_row"));
    std::vector<uint8_t> row(static_cast<std::size_t>(w));
    for (auto& c : row) c = static_cast<uint8_t>(r.below(colours));
    return row;
}

bool odd_binomial(int n, int k) { return k >= 0 && k <= n && (k & (n - k)) == 0; }

Grid from_rows(const std::vector<const char*>& rows) {
    Grid g(static_cast<int>(std::strlen(rows[0])), static_cast<int>(rows.size()));
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) g.at(x, y) = rows[static_cast<std::size_t>(y)][x] == '#' ? 1 : 0;
    return g;
}

// number of 4-connected pieces of the cells for which `in` holds
template <class In>
int pieces(int w, int h, bool wrap, In in) {
    std::vector<uint8_t> seen(static_cast<std::size_t>(w) * h, 0);
    std::vector<int> stack;
    int count = 0;
    for (int start = 0; start < w * h; ++start) {
        if (seen[static_cast<std::size_t>(start)] || !in(start % w, start / w)) continue;
        ++count;
        seen[static_cast<std::size_t>(start)] = 1;
        stack.push_back(start);
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            const int dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};
            for (int k = 0; k < 4; ++k) {
                int nx = i % w + dx[k], ny = i / w + dy[k];
                if (wrap) {
                    nx = (nx + w) % w;
                    ny = (ny + h) % h;
                } else if (nx < 0 || ny < 0 || nx >= w || ny >= h) {
                    continue;
                }
                const int j = ny * w + nx;
                if (seen[static_cast<std::size_t>(j)] || !in(nx, ny)) continue;
                seen[static_cast<std::size_t>(j)] = 1;
                stack.push_back(j);
            }
        }
    }
    return count;
}

}  // namespace

TEST_SUITE(automata_1d) {
    // rule 90 from one cell is Pascal's triangle mod 2
    {
        const int w = 129, rows = 60, c = w / 2;
        const Grid g = elementary(90, one_cell(w), rows);
        int bad = 0;
        for (int t = 0; t < rows; ++t)
            for (int x = 0; x < w; ++x) {
                const int k = x - c;
                const bool want = ((k + t) % 2 == 0) && odd_binomial(t, (k + t) / 2);
                bad += (g.get(x, t) != 0) != want;
            }
        CHECK(bad == 0, "rule 90: %d cells differ from Pascal's triangle mod 2", bad);
    }
    // rule 30: left XOR (centre OR right); its centre column starts 1101110011000101
    {
        const int w = 101, rows = 40;
        const Grid g = elementary(30, one_cell(w), rows);
        int bad = 0;
        for (int t = 0; t + 1 < rows; ++t)
            for (int x = 0; x < w; ++x) bad += g.get(x, t + 1) != (g.get(x - 1, t) ^ (g.get(x, t) | g.get(x + 1, t)));
        CHECK(bad == 0, "rule 30: %d cells differ from left XOR (centre OR right)", bad);
        const char* centre = "1101110011000101";
        for (int t = 0; centre[t]; ++t)
            CHECK(g.get(w / 2, t) == centre[t] - '0', "rule 30: centre column differs at step %d", t);
    }
    // simple rules: 204 copies, 170 shifts left, 240 shifts right, 0 clears, 51 inverts
    {
        const std::vector<uint8_t> row = random_row(37, 2, 3);
        const int n = static_cast<int>(row.size());
        const auto same = elementary_step(row, 204), left = elementary_step(row, 170), right = elementary_step(row, 240),
                   none = elementary_step(row, 0), inv = elementary_step(row, 51);
        int bad = 0;
        for (int i = 0; i < n; ++i) {
            bad += same[i] != row[i];
            bad += left[i] != row[(i + 1) % n];
            bad += right[i] != row[(i + n - 1) % n];
            bad += none[i] != 0;
            bad += inv[i] != (row[i] ^ 1);
        }
        CHECK(bad == 0, "simple elementary rules: %d cells wrong (the row is a ring)", bad);
    }
    // rules 90 and 150 are additive: the pattern of a XOR b is the XOR of the patterns
    for (int rule : {90, 150, 60}) {
        const std::vector<uint8_t> a = random_row(64, 2, 11), b = random_row(64, 2, 12);
        std::vector<uint8_t> ab(a.size());
        for (std::size_t i = 0; i < a.size(); ++i) ab[i] = a[i] ^ b[i];
        const Grid ga = elementary(rule, a, 48), gb = elementary(rule, b, 48), gab = elementary(rule, ab, 48);
        int bad = 0;
        for (std::size_t i = 0; i < gab.v.size(); ++i) bad += gab.v[i] != (ga.v[i] ^ gb.v[i]);
        CHECK(bad == 0, "rule %d is not additive: %d cells", rule, bad);
    }
    // totalistic rules with two colours are elementary rules: code 10 is rule 150, code 6 is rule 126
    {
        const std::vector<uint8_t> row = random_row(80, 2, 21);
        CHECK(totalistic1d(2, 10, row, 40) == elementary(150, row, 40), "totalistic code 10 (2 colours) is not rule 150");
        CHECK(totalistic1d(2, 6, row, 40) == elementary(126, row, 40), "totalistic code 6 (2 colours) is not rule 126");
    }
    // three colours: every cell follows the digit of its neighbourhood sum; mirror images stay mirror images
    {
        const int code = 1635, w = 60, rows = 30;
        const std::vector<uint8_t> row = random_row(w, 3, 22);
        const Grid g = totalistic1d(3, code, row, rows);
        int digits[7], c = code, bad = 0;
        for (int& d : digits) {
            d = c % 3;
            c /= 3;
        }
        for (int t = 0; t + 1 < rows; ++t)
            for (int x = 0; x < w; ++x) bad += g.get(x, t + 1) != digits[g.get(x - 1, t) + g.get(x, t) + g.get(x + 1, t)];
        CHECK(bad == 0, "totalistic code %d: %d cells do not follow the code", code, bad);
        std::vector<uint8_t> mirror(row.rbegin(), row.rend());
        const Grid gm = totalistic1d(3, code, mirror, rows);
        bad = 0;
        for (int t = 0; t < rows; ++t)
            for (int x = 0; x < w; ++x) bad += gm.get(x, t) != g.get(w - 1 - x, t);
        CHECK(bad == 0, "totalistic code %d: mirrored start gives %d cells that are not mirrored", code, bad);
    }
    // streaks: same stream, same picture; certain survival keeps every streak; no birth keeps an empty row empty
    {
        StreakParams p;
        const FeatureRng r(5, salt("test_streaks"));
        CHECK(streaks(48, 64, p, r) == streaks(48, 64, p, r), "streaks are not repeatable");
        StreakParams straight;
        straight.keep = 1.0;
        straight.wander = straight.split = straight.birth = 0.0;
        const Grid g = streaks(48, 64, straight, r);
        int bad = 0;
        for (int y = 1; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) bad += g.get(x, y) != g.get(x, 0);
        CHECK(bad == 0, "straight streaks: %d cells differ from the first row", bad);
        StreakParams dead;
        dead.start = 0.0;
        dead.birth = 0.0;
        CHECK(count_on(streaks(48, 64, dead, r)) == 0, "streaks appear without a start or a birth");
        const Grid live = streaks(48, 64, p, r);
        CHECK(count_on(live) > 48 * 64 / 20 && count_on(live) < 48 * 64 * 3 / 4, "default streaks cover %d of %d cells",
              count_on(live), 48 * 64);
    }
}

TEST_SUITE(automata_2d) {
    // notation and Wolfram's codes
    {
        const LifeRule life = life_rule("B3/S23");
        CHECK(life.born == (1u << 3) && life.survive == ((1u << 2) | (1u << 3)) && !life.von_neumann, "B3/S23 parsed wrongly");
        CHECK(wolfram_code(life) == 224, "Life's outer-totalistic code is %u, expected 224", wolfram_code(life));
        CHECK(wolfram_code(life_rule("B/S")) == 0, "the empty rule has code %u", wolfram_code(life_rule("B/S")));
        CHECK(wolfram_code(life_rule("B1/S")) == 4, "B1/S has code %u, expected 4", wolfram_code(life_rule("B1/S")));
        CHECK(life_rule("B1/S01234V").von_neumann, "the V suffix is not recognised");
    }
    const LifeRule life = life_rule("B3/S23");
    // Life: the block is still, the blinker has period 2, the glider moves one cell diagonally every 4 steps
    {
        const Grid block = from_rows({"......", "..##..", "..##..", "......", "......", "......"});
        CHECK(life_like(block, life, 1) == block, "Life: the block changed");
        const Grid blinker = from_rows({".....", ".....", ".###.", ".....", "....."});
        const Grid upright = from_rows({".....", "..#..", "..#..", "..#..", "....."});
        CHECK(life_like(blinker, life, 1) == upright, "Life: the blinker did not turn");
        CHECK(life_like(blinker, life, 2) == blinker, "Life: the blinker did not return after 2 steps");
        const Grid glider = from_rows({".#......", "..#.....", "###.....", "........", "........", "........", "........", "........"});
        CHECK(life_like(glider, life, 4) == shifted(glider, 1, 1), "Life: the glider did not move by (1, 1) in 4 steps");
        CHECK(life_like(glider, life, 32) == glider, "Life: the glider did not come back round an 8 x 8 torus in 32 steps");
    }
    // without wrap-around the cells beyond the edge are dead
    {
        const Grid row = from_rows({"###", "...", "..."});
        CHECK(life_like(row, life, 1, false) == from_rows({".#.", ".#.", "..."}), "Life without wrap-around: wrong step at the edge");
    }
    // every automaton commutes with shifts of the torus; symmetric ones with transposition too
    {
        const FeatureRng r(9, salt("test_2d"));
        const Grid g = random_grid(24, 20, 0.45, r);
        const Grid s = shifted(g, 5, -3);
        const LifeRule own = life_rule("B678/S45678");
        CHECK(life_like(s, own, 6) == shifted(life_like(g, own, 6), 5, -3), "B678/S45678 does not commute with a shift");
        CHECK(life_like(transposed(g), own, 6) == transposed(life_like(g, own, 6)), "B678/S45678 does not commute with transposition");
        const LifeRule vn = life_rule("B13/S13V");
        CHECK(life_like(s, vn, 5) == shifted(life_like(g, vn, 5), 5, -3), "a 4-neighbour rule does not commute with a shift");
        const LifeRule brain = life_rule("B2/S");
        const Grid g3 = random_states(24, 20, 3, r.fork(1));
        CHECK(generations(shifted(g3, 5, -3), brain, 3, 7) == shifted(generations(g3, brain, 3, 7), 5, -3),
              "a generations rule does not commute with a shift");
        const Grid g5 = random_states(24, 20, 5, r.fork(2));
        CHECK(cyclic(shifted(g5, 5, -3), 5, 1, false, 9) == shifted(cyclic(g5, 5, 1, false, 9), 5, -3),
              "the cyclic automaton does not commute with a shift");
        CHECK(greenberg_hastings(shifted(g5, 5, -3), 5, 1, true, 9) == shifted(greenberg_hastings(g5, 5, 1, true, 9), 5, -3),
              "Greenberg-Hastings does not commute with a shift");
        TuringParams tp;
        tp.r1 = 1.6;
        tp.r2 = 3.4;
        CHECK(activator_inhibitor(s, tp, 8) == shifted(activator_inhibitor(g, tp, 8), 5, -3),
              "the activator-inhibitor automaton does not commute with a shift");
        TuringParams wide = tp, tall = tp;
        wide.stretch_x = 1.5;
        wide.inhibit_x = 1.3;
        tall.stretch_y = 1.5;
        tall.inhibit_y = 1.3;
        CHECK(activator_inhibitor(transposed(g), tall, 8) == transposed(activator_inhibitor(g, wide, 8)),
              "the activator-inhibitor automaton: swapping the axes does not transpose the result");
    }
    // fixed cells never change, and the rest evolves around them
    {
        const FeatureRng r(10, salt("test_2d"));
        const Grid g = random_grid(24, 24, 0.5, r);
        Grid fixed(24, 24);
        for (int y = 0; y < 24; ++y)
            for (int x = 0; x < 24; ++x) fixed.at(x, y) = (x < 3 || y < 3 || x >= 21 || y >= 21) ? 1 : 0;
        const LifeRule own = life_rule("B678/S45678");
        const Grid out = life_like(g, own, 8, true, &fixed);
        int moved = 0, changed = 0;
        for (std::size_t i = 0; i < g.v.size(); ++i) {
            moved += fixed.v[i] && out.v[i] != g.v[i];
            changed += !fixed.v[i] && out.v[i] != g.v[i];
        }
        CHECK(moved == 0, "life_like changed %d fixed cells", moved);
        CHECK(changed > 0, "life_like changed nothing between the fixed cells");
        const Grid all(24, 24, 1);
        CHECK(life_like(g, own, 8, true, &all) == g, "life_like changed a fully fixed grid");
        TuringParams tp;
        const Grid ai = activator_inhibitor(g, tp, 6, true, &fixed);
        moved = 0;
        for (std::size_t i = 0; i < g.v.size(); ++i) moved += fixed.v[i] && ai.v[i] != g.v[i];
        CHECK(moved == 0, "activator_inhibitor changed %d fixed cells", moved);
    }
    // generations, Brian's Brain (B2/S/3): firing cells start dying, dying cells die
    {
        const LifeRule brain = life_rule("B2/S");
        const Grid g = random_states(20, 20, 3, FeatureRng(11, salt("test_2d")));
        const Grid out = generations(g, brain, 3, 1);
        int bad = 0;
        for (std::size_t i = 0; i < g.v.size(); ++i) {
            bad += g.v[i] == 1 && out.v[i] != 2;
            bad += g.v[i] == 2 && out.v[i] != 0;
            bad += g.v[i] == 0 && out.v[i] > 1;
        }
        CHECK(bad == 0, "Brian's Brain: %d cells break the rule", bad);
        // with two states a generations rule is the plain rule
        const Grid two = random_grid(20, 20, 0.4, FeatureRng(12, salt("test_2d")));
        CHECK(generations(two, life, 2, 5) == life_like(two, life, 5), "generations with two states differs from the plain rule");
    }
    // cyclic automaton: a cell stays or moves on by exactly one state
    {
        const Grid g = random_states(24, 24, 6, FeatureRng(13, salt("test_2d")));
        const Grid out = cyclic(g, 6, 1, false, 1);
        int bad = 0;
        for (std::size_t i = 0; i < g.v.size(); ++i) bad += out.v[i] != g.v[i] && out.v[i] != (g.v[i] + 1) % 6;
        CHECK(bad == 0, "cyclic automaton: %d cells jumped", bad);
    }
    // Greenberg-Hastings: one excited cell sends out a diamond-shaped ring
    {
        const int n = 41, c = n / 2, states = 4;
        Grid g(n, n);
        g.at(c, c) = 1;
        for (int t = 1; t <= 12; ++t) {
            g = greenberg_hastings(g, states, 1, false, 1);
            int bad = 0;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const int d = std::abs(x - c) + std::abs(y - c);
                    const int age = t - d;  // steps since the ring passed
                    const int want = (age >= 0 && age < states - 1) ? age + 1 : 0;
                    bad += g.get(x, y) != want;
                }
            CHECK(bad == 0, "Greenberg-Hastings: %d cells off the ring after %d steps", bad, t);
        }
    }
    // activator-inhibitor: an empty field stays empty; a random one settles into a pattern
    {
        TuringParams tp;
        CHECK(count_on(activator_inhibitor(Grid(32, 32), tp, 5)) == 0, "the activator-inhibitor automaton lit an empty field");
        const Grid g = random_grid(48, 48, 0.5, FeatureRng(14, salt("test_2d")));
        const Grid a = activator_inhibitor(g, tp, 30);
        const Grid b = activator_inhibitor(a, tp, 1);
        const int on = count_on(a), cells = 48 * 48;
        CHECK(on > cells / 5 && on < cells * 4 / 5, "balanced activator-inhibitor pattern covers %d of %d cells", on, cells);
        int flips = 0;
        for (std::size_t i = 0; i < a.v.size(); ++i) flips += a.v[i] != b.v[i];
        CHECK(flips * 50 < cells, "activator-inhibitor pattern has not settled: %d cells still change", flips);
        // spots when inhibition is stronger, holes when it is weaker
        TuringParams spots = tp, holes = tp;
        spots.ratio = 1.5;
        holes.ratio = 0.7;
        const int on_spots = count_on(activator_inhibitor(g, spots, 30)), on_holes = count_on(activator_inhibitor(g, holes, 30));
        CHECK(on_spots < on && on < on_holes, "coverage does not follow the inhibition weight: %d, %d, %d", on_spots, on, on_holes);
    }
    // activator-inhibitor: a step is the rule applied cell by cell. The share of cells that are on within r1 is
    // weighed against the share between r1 and r2 (both radii in stretched cells); off the grid counts as off
    // unless the grid wraps around, also when a neighbourhood is wider than the grid.
    {
        struct Case {
            int w, h;
            TuringParams p;
        };
        std::vector<Case> cases;
        cases.push_back({24, 20, {}});
        cases.push_back({20, 14, {}});
        cases.back().p.r1 = 2.0, cases.back().p.r2 = 3.4, cases.back().p.ratio = 1.25, cases.back().p.stretch_x = 4.0;
        cases.push_back({17, 23, {}});
        cases.back().p.r1 = 1.6, cases.back().p.r2 = 3.6, cases.back().p.ratio = 0.75, cases.back().p.stretch_y = 2.5, cases.back().p.inhibit_x = 1.5;
        cases.push_back({9, 7, {}});
        cases.back().p.inhibit_y = 0.5;  // (here the activators reach further up and down than the inhibitors)
        int number = 0;
        for (const Case& c : cases) {
            const TuringParams& p = c.p;
            const FeatureRng r(15, salt("test_2d"));
            const Grid g = random_grid(c.w, c.h, 0.5, r.fork(static_cast<uint64_t>(number)));
            const Grid fixed = random_grid(c.w, c.h, 0.2, r.fork(static_cast<uint64_t>(100 + number)));
            for (const bool wrap : {true, false})
                for (const bool some_fixed : {false, true}) {
                    const int reach = static_cast<int>(p.r2 * std::max({p.stretch_x, p.stretch_y, p.stretch_x * p.inhibit_x, p.stretch_y * p.inhibit_y})) + 1;
                    Grid want = g;
                    for (int y = 0; y < c.h; ++y)
                        for (int x = 0; x < c.w; ++x) {
                            if (some_fixed && fixed.get(x, y)) continue;
                            long near = 0, near_on = 0, ring = 0, ring_on = 0;
                            for (int dy = -reach; dy <= reach; ++dy)
                                for (int dx = -reach; dx <= reach; ++dx) {
                                    const double ux = dx / p.stretch_x, uy = dy / p.stretch_y;
                                    const double vx = dx / (p.stretch_x * p.inhibit_x), vy = dy / (p.stretch_y * p.inhibit_y);
                                    const bool on = (wrap ? g.get(x + dx, y + dy) : g.open(x + dx, y + dy)) != 0;
                                    if (ux * ux + uy * uy <= p.r1 * p.r1) ++near, near_on += on;
                                    else if (vx * vx + vy * vy <= p.r2 * p.r2) ++ring, ring_on += on;
                                }
                            // near_on / near against ratio * ring_on / ring (the ratios used here are whole 1024ths)
                            const long lhs = near_on * ring * 1024, rhs = ring_on * near * static_cast<long>(p.ratio * 1024.0 + 0.5);
                            if (lhs > rhs) want.at(x, y) = 1;
                            else if (lhs < rhs) want.at(x, y) = 0;
                        }
                    const Grid got = activator_inhibitor(g, p, 1, wrap, some_fixed ? &fixed : nullptr);
                    int bad = 0;
                    for (std::size_t i = 0; i < got.v.size(); ++i) bad += got.v[i] != want.v[i];
                    CHECK(bad == 0, "activator-inhibitor, case %d (%s, %s): %d cells differ from the rule applied by hand", number, wrap ? "wrapping" : "open",
                          some_fixed ? "some cells fixed" : "all free", bad);
                }
            ++number;
        }
    }
}

TEST_SUITE(automata_growth) {
    const FeatureRng base(21, salt("test_growth"));
    // seeds keep their distance, from each other and from cells that are taken
    {
        Labels l(48, 40);
        for (int y = 0; y < 40; ++y) l.at(0, y) = 7;  // a column that is already taken
        SeedParams sp;
        sp.min_dist = sp.max_dist = 7.0;
        sp.clear = 4.0;
        const int next = scatter_seeds(l, sp, 100, base, true);
        std::vector<std::pair<int, int>> seeds;
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 48; ++x)
                if (l.get(x, y) >= 100) seeds.push_back({x, y});
        CHECK(static_cast<int>(seeds.size()) == next - 100 && seeds.size() >= 20, "%zu seeds on the grid, labels up to %d", seeds.size(), next);
        int close = 0, crowding = 0;
        for (std::size_t i = 0; i < seeds.size(); ++i) {
            const int wx = std::min(seeds[i].first, 48 - seeds[i].first);
            crowding += wx < 4;
            for (std::size_t j = i + 1; j < seeds.size(); ++j) {
                int dx = std::abs(seeds[i].first - seeds[j].first), dy = std::abs(seeds[i].second - seeds[j].second);
                dx = std::min(dx, 48 - dx);
                dy = std::min(dy, 40 - dy);
                close += dx * dx + dy * dy < 49;
            }
        }
        CHECK(close == 0, "%d pairs of seeds are closer than the minimum distance", close);
        CHECK(crowding == 0, "%d seeds are too close to the taken column", crowding);
        // no room is left: every free cell is within reach of a seed or of the column
        int room = 0;
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 48; ++x) {
                if (std::min(x, 48 - x) < 4) continue;
                bool covered = false;
                for (const auto& s : seeds) {
                    int dx = std::abs(s.first - x), dy = std::abs(s.second - y);
                    dx = std::min(dx, 48 - dx);
                    dy = std::min(dy, 40 - dy);
                    covered = covered || dx * dx + dy * dy < 49;
                }
                room += !covered;
            }
        CHECK(room == 0, "%d cells could still take a seed", room);
    }
    // the race: every cell is claimed, regions are in one piece, taken cells stay
    {
        Labels seeds(40, 40);
        SeedParams sp;
        sp.min_dist = 6.0;
        sp.max_dist = 9.0;
        const int next = scatter_seeds(seeds, sp, 1, base.fork(1), true);
        RaceParams rp;
        rp.joints = false;
        std::vector<int32_t> cost;
        const Labels out = growth_race(seeds, rp, base.fork(2), true, &cost);
        int unclaimed = 0, moved = 0;
        for (std::size_t i = 0; i < out.v.size(); ++i) {
            unclaimed += !Labels::region(out.v[i]);
            moved += seeds.v[i] != 0 && out.v[i] != seeds.v[i];
        }
        CHECK(unclaimed == 0, "growth race left %d cells unclaimed", unclaimed);
        CHECK(moved == 0, "growth race changed %d seed cells", moved);
        // carrying a race on from any part of its result gives the same result
        Labels part = out;
        std::vector<int32_t> part_cost = cost;
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 40; ++x)
                if (x >= 6 && x < 34 && y >= 6 && y < 34 && seeds.get(x, y) == 0) part.at(x, y) = 0;
        const Labels resumed = growth_race(part, rp, base.fork(2), true, &part_cost);
        int differ = 0, cost_differs = 0;
        for (std::size_t i = 0; i < out.v.size(); ++i) {
            differ += resumed.v[i] != out.v[i];
            cost_differs += part_cost[i] != cost[i];
        }
        CHECK(differ == 0 && cost_differs == 0, "a race carried on differs from the race run at once: %d labels, %d costs", differ, cost_differs);
        // with joints: walls between regions, every region in one piece and still holding its seed
        rp.joints = true;
        const Labels jointed = growth_race(seeds, rp, base.fork(2), true);
        int touching = 0, walls = 0;
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 40; ++x) {
                const uint16_t a = jointed.get(x, y);
                walls += a == Labels::kWall;
                if (!Labels::region(a)) continue;
                for (const auto& d : {std::pair<int, int>{1, 0}, std::pair<int, int>{0, 1}}) {
                    const uint16_t b = jointed.get(x + d.first, y + d.second);
                    touching += Labels::region(b) && b != a;
                }
            }
        CHECK(touching == 0, "%d pairs of cells of different regions touch despite the joints", touching);
        CHECK(walls > 40 && walls < 40 * 40 / 2, "%d wall cells", walls);
        for (int label = 1; label < next; ++label) {
            const int n = pieces(40, 40, true, [&](int x, int y) { return jointed.get(x, y) == label; });
            CHECK(n == 1, "region %d is in %d pieces", label, n);
        }
    }
    // two seeds, no jitter: the grid splits down the middle; a wall keeps a region out
    {
        Labels l(21, 9);
        l.at(4, 4) = 1;
        l.at(16, 4) = 2;
        RaceParams rp;
        rp.jitter = 0;
        rp.joints = false;
        const Labels out = growth_race(l, rp, base, false);
        int bad = 0;
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < 21; ++x) bad += out.get(x, y) != (x <= 10 ? 1 : 2);  // the tie on the middle column goes to the smaller label
        CHECK(bad == 0, "two seeds without jitter: %d cells on the wrong side", bad);
        Labels walled(21, 9);
        walled.at(4, 4) = 1;
        walled.at(16, 4) = 2;
        for (int y = 0; y < 9; ++y) walled.at(7, y) = Labels::kWall;
        const Labels kept = growth_race(walled, rp, base, false);
        bad = 0;
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < 21; ++x) bad += kept.get(x, y) != (x < 7 ? 1 : x == 7 ? Labels::kWall : 2);
        CHECK(bad == 0, "a wall across the grid: %d cells wrong", bad);
        // reach: cells too far from any region stay free
        Labels far(21, 9);
        far.at(4, 4) = 1;
        rp.reach = 3;
        const Labels near = growth_race(far, rp, base, false);
        bad = 0;
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < 21; ++x) {
                const int d = std::max(std::abs(x - 4), std::abs(y - 4));
                bad += d > 3 && near.get(x, y) != 0;
                bad += std::abs(x - 4) + std::abs(y - 4) <= 2 && near.get(x, y) != 1;
            }
        CHECK(bad == 0, "limited reach: %d cells wrong", bad);
    }
    // Eden growth: exactly `count` cells join, the cluster stays in one piece and inside the allowed area
    {
        Grid g(32, 32);
        g.at(16, 16) = 1;
        Grid allowed(32, 32);
        for (int y = 4; y < 28; ++y)
            for (int x = 4; x < 28; ++x) allowed.at(x, y) = 1;
        const Grid out = eden(g, 200, base.fork(3), true, &allowed);
        CHECK(count_on(out) == 201, "Eden growth: %d cells, expected 201", count_on(out));
        CHECK(pieces(32, 32, true, [&](int x, int y) { return out.get(x, y) != 0; }) == 1, "Eden cluster is not in one piece");
        int outside = 0;
        for (std::size_t i = 0; i < out.v.size(); ++i) outside += out.v[i] && !allowed.v[i];
        CHECK(outside == 0, "Eden growth left the allowed area: %d cells", outside);
        CHECK(count_on(eden(g, 10000, base.fork(3), true, &allowed)) == 24 * 24, "Eden growth did not fill the allowed area");
    }
    // aggregation: the cluster grows, in one piece
    {
        Grid g(40, 40);
        g.at(20, 20) = 1;
        const Grid out = dla(g, 150, base.fork(4), true);
        CHECK(count_on(out) > 100 && count_on(out) <= 151, "aggregation: %d cells", count_on(out));
        CHECK(pieces(40, 40, true, [&](int x, int y) { return out.get(x, y) != 0; }) == 1, "aggregate is not in one piece");
        CHECK(out == dla(g, 150, base.fork(4), true), "aggregation is not repeatable");
    }
    // labelled pieces: numbered in reading order, joined across the edge only on a torus
    {
        Grid g(6, 4);
        const char* art[4] = {"#..#.#", "#....#", "..##..", "#....."};
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 6; ++x) g.at(x, y) = art[y][x] == '#';
        const Labels open = label_pieces(g, false), torus = label_pieces(g, true);
        const uint16_t W = Labels::kWall;
        const std::vector<uint16_t> want_open = {1, W, W, 2, W, 3, 1, W, W, W, W, 3, W, W, 4, 4, W, W, 5, W, W, W, W, W};
        const std::vector<uint16_t> want_torus = {1, W, W, 2, W, 1, 1, W, W, W, W, 1, W, W, 3, 3, W, W, 1, W, W, W, W, W};
        CHECK(open.v == want_open, "pieces on an open grid are labelled wrongly");
        CHECK(torus.v == want_torus, "pieces on a torus are labelled wrongly");
    }
}

TEST_SUITE(automata_ornament) {
    // sandpile: stable, and the result does not depend on the order of toppling
    {
        const int w = 17, h = 13;
        FeatureRng r(31, salt("test_sand"));
        std::vector<int> a(static_cast<std::size_t>(w) * h), b(a.size()), sum(a.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            a[i] = r.below(9);
            b[i] = r.below(9);
            sum[i] = a[i] + b[i];
        }
        const std::vector<int> at_once = sandpile_stabilise(sum, w, h);
        std::vector<int> in_turn = sandpile_stabilise(a, w, h);
        for (std::size_t i = 0; i < in_turn.size(); ++i) in_turn[i] += b[i];
        in_turn = sandpile_stabilise(in_turn, w, h);
        CHECK(at_once == in_turn, "sandpile: toppling a + b at once differs from toppling a first");
        CHECK(*std::max_element(at_once.begin(), at_once.end()) < 4, "sandpile: a cell still holds four grains or more");
        // toppling one cell at a time, from the far end, gives the same pile
        std::vector<int> slow = sum;
        for (bool again = true; again;) {
            again = false;
            for (int i = w * h - 1; i >= 0; --i) {
                if (slow[static_cast<std::size_t>(i)] < 4) continue;
                slow[static_cast<std::size_t>(i)] -= 4;
                const int x = i % w, y = i / w;
                if (x > 0) ++slow[static_cast<std::size_t>(i - 1)];
                if (x + 1 < w) ++slow[static_cast<std::size_t>(i + 1)];
                if (y > 0) ++slow[static_cast<std::size_t>(i - w)];
                if (y + 1 < h) ++slow[static_cast<std::size_t>(i + w)];
                again = true;
            }
        }
        CHECK(slow == at_once, "sandpile: toppling one cell at a time gives a different pile");
    }
    // the identity: adding it to itself, or to the full pile, changes nothing; it has the square's symmetry
    {
        const int n = 16;
        const Grid id = sandpile_identity(n, n);
        std::vector<int> twice(id.v.size()), full(id.v.size());
        for (std::size_t i = 0; i < id.v.size(); ++i) {
            twice[i] = 2 * id.v[i];
            full[i] = 3 + id.v[i];
        }
        twice = sandpile_stabilise(twice, n, n);
        full = sandpile_stabilise(full, n, n);
        int bad = 0, bad_full = 0, asym = 0;
        for (std::size_t i = 0; i < id.v.size(); ++i) {
            bad += twice[i] != id.v[i];
            bad_full += full[i] != 3;
        }
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) asym += id.get(x, y) != id.get(n - 1 - x, y) || id.get(x, y) != id.get(y, x);
        CHECK(bad == 0, "sandpile identity plus itself differs from itself in %d cells", bad);
        CHECK(bad_full == 0, "sandpile identity changes the full pile in %d cells", bad_full);
        CHECK(asym == 0, "sandpile identity is not symmetric: %d cells", asym);
        CHECK(count_on(id) > n * n / 2, "sandpile identity is mostly empty");
        const Grid drop = sandpile_drop(n + 1, n + 1, 400);
        asym = 0;
        for (int y = 0; y <= n; ++y)
            for (int x = 0; x <= n; ++x) asym += drop.get(x, y) != drop.get(n - x, y) || drop.get(x, y) != drop.get(y, x);
        CHECK(asym == 0, "a pile dropped on the centre is not symmetric: %d cells", asym);
    }
    // rotor-router: every particle settles on a cell of its own, the blob is in one piece and round
    {
        const int n = 41, particles = 400;
        const Grid g = rotor_router(n, n, particles);
        CHECK(count_on(g) == particles, "rotor-router: %d cells for %d particles", count_on(g), particles);
        CHECK(pieces(n, n, false, [&](int x, int y) { return g.get(x, y) != 0; }) == 1, "rotor-router blob is not in one piece");
        int far = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int dx = x - n / 2, dy = y - n / 2;
                far += g.get(x, y) != 0 && dx * dx + dy * dy > 14 * 14;  // a disc of 400 cells has radius 11.3
            }
        CHECK(far == 0, "rotor-router blob is not round: %d cells far out", far);
    }
    // ants: Langton's ant returns to an empty grid... never; but four ants in a pinwheel keep quarter-turn symmetry
    {
        const int n = 32;
        const Grid one = ant(n, n, "RL", 500);
        CHECK(count_on(one) > 0 && count_on(one) <= 500, "Langton's ant: %d cells after 500 steps", count_on(one));
        // the first step: the ant turns right on an empty cell, colours it and leaves
        const Grid first = ant(n, n, "RL", 1);
        CHECK(count_on(first) == 1 && first.get(n / 2, n / 2) == 1, "Langton's ant: wrong first step");
        for (const char* rule : {"RL", "LLRR", "LRRRRRLLR", "RRLLLRLLLRRR"}) {
            const Grid g = ant(n, n, rule, 3000, 4);
            int asym = 0;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) asym += g.get(x, y) != g.get(n - 1 - y, x);
            CHECK(asym == 0, "four ants, rule %s: %d cells break the quarter-turn symmetry", rule, asym);
            CHECK(count_on(g) > 0, "four ants, rule %s: empty grid", rule);
        }
    }
}

TEST_SUITE(automata_wireworld) {
    // A straight wire carries an electron a cell a step, and it dies at the end.
    {
        Grid g(12, 3);
        for (int x = 0; x < 12; ++x) g.at(x, 1) = kWireConductor;
        g.at(1, 1) = kWireHead;
        g.at(0, 1) = kWireTail;
        for (int s = 1; s <= 9; ++s) {
            const Grid n = wireworld(g, s);
            int heads = 0, at = -1;
            for (int x = 0; x < 12; ++x)
                if (n.get(x, 1) == kWireHead) ++heads, at = x;
            CHECK(heads == 1 && at == 1 + s && n.get(at - 1, 1) == kWireTail, "wireworld: after %d steps the head is at %d (%d heads)", s, at, heads);
        }
        const Grid end = wireworld(g, 14);
        int left = 0;
        for (const uint8_t v : end.v) left += v == kWireHead || v == kWireTail;
        CHECK(left == 0, "wireworld: %d cells of the electron are left after it ran off the end", left);
        // only conductor turns into a head; what is empty stays so
        CHECK(wireworld(Grid(5, 5), 3).v == Grid(5, 5).v, "wireworld: an empty grid does not stay empty");
    }
    // A loop with its corners cut off: the electrons run round it, and every eighth generation it is the same again.
    for (int side = 4; side <= 18; side += 2) {
        const Grid loop = wire_loop(side);
        int cells = 0, heads = 0, tails = 0;
        for (const uint8_t v : loop.v) cells += v != kWireEmpty, heads += v == kWireHead, tails += v == kWireTail;
        CHECK(cells == 4 * (side - 2) && heads == cells / 8 && tails == heads, "loop of side %d: %d cells, %d heads, %d tails", side, cells, heads, tails);
        // every cell of the loop touches exactly two others
        int odd = 0;
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x) {
                if (loop.get(x, y) == kWireEmpty) continue;
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) n += (dx || dy) && loop.open(x + dx, y + dy) != kWireEmpty;
                odd += n != 2;
            }
        CHECK(odd == 0, "loop of side %d: %d cells touch more or fewer than two others", side, odd);
        int steady = 0;
        for (int s = 0; s < 8; ++s) {
            const Grid at = wireworld(loop, s);
            int h = 0;
            for (const uint8_t v : at.v) h += v == kWireHead;
            steady += h == heads && at.v == wire_loop(side, s).v;
        }
        CHECK(steady == 8, "loop of side %d: only %d of 8 generations are the loop with its electrons moved on", side, steady);
        CHECK(wireworld(loop, 8).v == loop.v && wireworld(loop, 1).v != loop.v, "loop of side %d does not come round in eight generations", side);
    }
    // With square corners an electron cuts across each corner a step early, and a loop of 32 cells with four
    // electrons eight apart runs wild: it does not come round in eight generations, and the heads multiply.
    {
        const int side = 9;
        Grid g(side, side);
        std::vector<std::pair<int, int>> cells;
        for (int x = 0; x < side; ++x) cells.push_back({x, 0});
        for (int y = 1; y < side; ++y) cells.push_back({side - 1, y});
        for (int x = side - 2; x >= 0; --x) cells.push_back({x, side - 1});
        for (int y = side - 2; y >= 1; --y) cells.push_back({0, y});
        for (const auto& c : cells) g.at(c.first, c.second) = kWireConductor;
        for (int e = 0; e < 4; ++e) {
            g.at(cells[static_cast<std::size_t>(8 * e + 1)].first, cells[static_cast<std::size_t>(8 * e + 1)].second) = kWireHead;
            g.at(cells[static_cast<std::size_t>(8 * e)].first, cells[static_cast<std::size_t>(8 * e)].second) = kWireTail;
        }
        const Grid later = wireworld(g, 40);
        int heads = 0;
        for (const uint8_t v : later.v) heads += v == kWireHead;
        CHECK(cells.size() == 32 && heads > 4 && wireworld(later, 8).v != later.v, "a loop with square corners: %d heads after 40 generations", heads);
    }
}
