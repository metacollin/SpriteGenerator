// Tile generator: the automata toolbox (see automata.hpp).
#include "spritegen/tiles/automata.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <queue>

namespace spritegen::tiles {

namespace {

// neighbours, clockwise from east; even entries are the four orthogonal ones
const int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
const int kDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};

// how many of the 8 (or 4) neighbours of (x, y) hold `value`
int neighbours(const Grid& g, int x, int y, uint8_t value, bool moore, bool wrap) {
    int n = 0;
    for (int k = 0; k < 8; k += moore ? 1 : 2) {
        const int nx = x + kDx[k], ny = y + kDy[k];
        n += (wrap ? g.get(nx, ny) : g.open(nx, ny)) == value;
    }
    return n;
}

int isqrt(int64_t v) {
    int64_t r = 0;
    while ((r + 1) * (r + 1) <= v) ++r;
    return static_cast<int>(r);
}

}  // namespace

// ================================================================ grids ==

Grid random_grid(int w, int h, double density, FeatureRng rng) {
    Grid g(w, h);
    for (auto& c : g.v) c = rng.chance(density) ? 1 : 0;
    return g;
}

Grid random_states(int w, int h, int states, FeatureRng rng) {
    Grid g(w, h);
    for (auto& c : g.v) c = static_cast<uint8_t>(rng.below(states));
    return g;
}

Grid shifted(const Grid& g, int dx, int dy) {
    Grid out(g.w, g.h);
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) out.at(x + dx, y + dy) = g.v[static_cast<std::size_t>(y) * g.w + x];
    return out;
}

Grid transposed(const Grid& g) {
    Grid out(g.h, g.w);
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) out.v[static_cast<std::size_t>(x) * g.h + y] = g.v[static_cast<std::size_t>(y) * g.w + x];
    return out;
}

int count_on(const Grid& g) {
    int n = 0;
    for (uint8_t c : g.v) n += c != 0;
    return n;
}

// ======================================================== one dimension ==

std::vector<uint8_t> elementary_step(const std::vector<uint8_t>& row, int rule) {
    const int n = static_cast<int>(row.size());
    std::vector<uint8_t> out(row.size());
    for (int i = 0; i < n; ++i) {
        const int l = row[(i + n - 1) % n] & 1, c = row[i] & 1, r = row[(i + 1) % n] & 1;
        out[i] = static_cast<uint8_t>((rule >> (4 * l + 2 * c + r)) & 1);
    }
    return out;
}

Grid elementary(int rule, const std::vector<uint8_t>& first, int rows) {
    const int w = static_cast<int>(first.size());
    Grid g(w, rows);
    std::vector<uint8_t> row(first.size());
    for (int x = 0; x < w; ++x) row[x] = first[x] & 1;
    for (int y = 0; y < rows; ++y) {
        std::copy(row.begin(), row.end(), g.v.begin() + static_cast<std::ptrdiff_t>(y) * w);
        row = elementary_step(row, rule);
    }
    return g;
}

Grid totalistic1d(int colours, int code, const std::vector<uint8_t>& first, int rows) {
    std::vector<uint8_t> digit(static_cast<std::size_t>(3 * (colours - 1) + 1));
    for (auto& d : digit) {
        d = static_cast<uint8_t>(code % colours);
        code /= colours;
    }
    const int w = static_cast<int>(first.size());
    Grid g(w, rows);
    std::vector<uint8_t> row(first.size()), next(first.size());
    for (int x = 0; x < w; ++x) row[x] = static_cast<uint8_t>(first[x] % colours);
    for (int y = 0; y < rows; ++y) {
        std::copy(row.begin(), row.end(), g.v.begin() + static_cast<std::ptrdiff_t>(y) * w);
        for (int x = 0; x < w; ++x) next[x] = digit[row[(x + w - 1) % w] + row[x] + row[(x + 1) % w]];
        row.swap(next);
    }
    return g;
}

Grid streaks(int w, int rows, const StreakParams& p, FeatureRng rng, bool wrap) {
    Grid g(w, rows);
    std::vector<uint8_t> row(static_cast<std::size_t>(w)), next(static_cast<std::size_t>(w));
    for (auto& c : row) c = rng.chance(p.start) ? 1 : 0;
    const auto put = [&](int x) {
        if (wrap) x = ((x % w) + w) % w;
        if (x >= 0 && x < w) next[x] = 1;
    };
    for (int y = 0; y < rows; ++y) {
        std::copy(row.begin(), row.end(), g.v.begin() + static_cast<std::ptrdiff_t>(y) * w);
        std::fill(next.begin(), next.end(), uint8_t{0});
        for (int x = 0; x < w; ++x) {
            // the same four draws for every cell, so one change does not shift the rest
            const double u_keep = rng.uniform();
            const double u_side = rng.uniform();
            const double u_split = rng.uniform();
            const double u_birth = rng.uniform();
            if (row[x]) {
                const int side = u_side < p.wander * 0.5 ? -1 : (u_side < p.wander ? 1 : 0);
                if (u_keep < p.keep) put(x + side);
                if (u_split < p.split) put(x + (u_split < p.split * 0.5 ? -1 : 1));
            } else if (u_birth < p.birth) {
                put(x);
            }
        }
        row.swap(next);
    }
    return g;
}

// ======================================================= two dimensions ==

LifeRule life_rule(const char* text) {
    LifeRule r;
    uint16_t* cur = nullptr;
    for (const char* p = text; *p; ++p) {
        const char ch = *p;
        if (ch == 'B' || ch == 'b') cur = &r.born;
        else if (ch == 'S' || ch == 's') cur = &r.survive;
        else if (ch == 'V' || ch == 'v') r.von_neumann = true;
        else if (ch >= '0' && ch <= '8' && cur) *cur = static_cast<uint16_t>(*cur | (1u << (ch - '0')));
    }
    return r;
}

uint32_t wolfram_code(const LifeRule& r) {
    uint32_t code = 0;
    for (int n = 0; n <= 8; ++n) {
        if ((r.born >> n) & 1) code |= 1u << (2 * n);
        if ((r.survive >> n) & 1) code |= 1u << (2 * n + 1);
    }
    return code;
}

Grid life_like(Grid g, const LifeRule& r, int steps, bool wrap, const Grid* fixed) {
    for (auto& c : g.v) c = c ? 1 : 0;
    Grid next(g.w, g.h);
    for (int s = 0; s < steps; ++s) {
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * g.w + x;
                if (fixed && fixed->v[i]) {
                    next.v[i] = g.v[i];
                    continue;
                }
                const int n = neighbours(g, x, y, 1, !r.von_neumann, wrap);
                next.v[i] = static_cast<uint8_t>(((g.v[i] ? r.survive : r.born) >> n) & 1);
            }
        std::swap(g.v, next.v);
    }
    return g;
}

Grid generations(Grid g, const LifeRule& r, int states, int steps, bool wrap) {
    Grid next(g.w, g.h);
    for (int s = 0; s < steps; ++s) {
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * g.w + x;
                const uint8_t c = g.v[i];
                if (c >= 2) {
                    next.v[i] = c + 1 >= states ? uint8_t{0} : static_cast<uint8_t>(c + 1);
                    continue;
                }
                const int n = neighbours(g, x, y, 1, !r.von_neumann, wrap);
                if (c == 0) next.v[i] = static_cast<uint8_t>((r.born >> n) & 1);
                else next.v[i] = ((r.survive >> n) & 1) ? uint8_t{1} : (states > 2 ? uint8_t{2} : uint8_t{0});
            }
        std::swap(g.v, next.v);
    }
    return g;
}

Grid cyclic(Grid g, int states, int threshold, bool moore, int steps) {
    Grid next(g.w, g.h);
    for (int s = 0; s < steps; ++s) {
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * g.w + x;
                const uint8_t want = static_cast<uint8_t>((g.v[i] + 1) % states);
                next.v[i] = neighbours(g, x, y, want, moore, true) >= threshold ? want : g.v[i];
            }
        std::swap(g.v, next.v);
    }
    return g;
}

Grid greenberg_hastings(Grid g, int states, int threshold, bool moore, int steps) {
    Grid next(g.w, g.h);
    for (int s = 0; s < steps; ++s) {
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * g.w + x;
                const uint8_t c = g.v[i];
                if (c == 0) next.v[i] = neighbours(g, x, y, 1, moore, true) >= threshold ? 1 : 0;
                else next.v[i] = c + 1 >= states ? uint8_t{0} : static_cast<uint8_t>(c + 1);
            }
        std::swap(g.v, next.v);
    }
    return g;
}

Grid activator_inhibitor(Grid g, const TuringParams& p, int steps, bool wrap, const Grid* fixed) {
    // The two neighbourhoods, as runs of cells along a row: counting a run
    // takes two look-ups in the running sums of that row.
    struct Run {
        int dy, lo, hi;
    };
    std::vector<Run> act, inh;
    int64_t n1 = 0, n2 = 0;
    const auto add = [](std::vector<Run>& runs, int64_t& n, int dx, int dy) {
        if (!runs.empty() && runs.back().dy == dy && runs.back().hi == dx - 1) ++runs.back().hi;
        else runs.push_back({dy, dx, dx});
        ++n;
    };
    const double ax = p.stretch_x, ay = p.stretch_y;
    const double ix = p.stretch_x * p.inhibit_x, iy = p.stretch_y * p.inhibit_y;
    const double reach = p.r2 * std::max(std::max(ax, ay), std::max(ix, iy));
    const int R = static_cast<int>(reach) + 1;
    for (int dy = -R; dy <= R; ++dy)
        for (int dx = -R; dx <= R; ++dx) {
            const double ux = dx / ax, uy = dy / ay;
            const double vx = dx / ix, vy = dy / iy;
            if (ux * ux + uy * uy <= p.r1 * p.r1) add(act, n1, dx, dy);
            else if (vx * vx + vy * vy <= p.r2 * p.r2) add(inh, n2, dx, dy);
        }
    const int64_t ratio = static_cast<int64_t>(p.ratio * 1024.0 + 0.5);
    for (auto& c : g.v) c = c ? 1 : 0;
    Grid next(g.w, g.h);
    // sum[row y + R][x + R]: how many cells are on in row y from column -R up
    // to, not including, column x; for R rows and columns around the grid
    const std::size_t stride = static_cast<std::size_t>(g.w) + 2 * R + 1;
    std::vector<int32_t> sum(stride * (static_cast<std::size_t>(g.h) + 2 * R));
    const auto count = [&](const std::vector<Run>& runs, int x, int y) {
        int64_t n = 0;
        for (const Run& r : runs) {
            const int32_t* row = &sum[static_cast<std::size_t>(y + r.dy + R) * stride + static_cast<std::size_t>(x + R)];
            n += row[r.hi + 1] - row[r.lo];
        }
        return n;
    };
    for (int s = 0; s < steps; ++s) {
        for (int y = -R; y < g.h + R; ++y) {
            int32_t* row = &sum[static_cast<std::size_t>(y + R) * stride];
            row[0] = 0;
            for (int x = -R; x < g.w + R; ++x) row[x + R + 1] = row[x + R] + (wrap ? g.get(x, y) : g.open(x, y));
        }
        bool changed = false;
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * g.w + x;
                next.v[i] = g.v[i];
                if (fixed && fixed->v[i]) continue;
                const int64_t a = count(act, x, y), b = count(inh, x, y);
                const int64_t lhs = a * n2 * 1024, rhs = b * n1 * ratio;
                if (lhs > rhs) next.v[i] = 1;
                else if (lhs < rhs) next.v[i] = 0;
                changed = changed || next.v[i] != g.v[i];
            }
        std::swap(g.v, next.v);
        if (!changed) break;
    }
    return g;
}

// ================================================================ growth ==

int scatter_seeds(Labels& l, const SeedParams& p, int first, FeatureRng rng, bool wrap) {
    const int w = l.w, h = l.h;
    const std::size_t n = l.v.size();
    // every cell once, in random order
    std::vector<uint32_t> order(n);
    for (std::size_t i = 0; i < n; ++i) order[i] = static_cast<uint32_t>(i);
    FeatureRng shuffle = rng.fork(1);
    for (std::size_t i = n; i > 1; --i) std::swap(order[i - 1], order[static_cast<std::size_t>(shuffle.below(static_cast<int>(i)))]);

    const auto dist2 = [&](int x0, int y0, int x1, int y1) {
        int dx = x1 - x0, dy = y1 - y0;
        if (wrap) {
            dx = ((dx % w) + w) % w;
            dy = ((dy % h) + h) % h;
            if (dx > w - dx) dx -= w;
            if (dy > h - dy) dy -= h;
        }
        const double sx = dx / p.stretch_x;
        return sx * sx + static_cast<double>(dy) * dy;
    };
    // cells too close to something that is already there
    std::vector<uint8_t> blocked(n, 0);
    const int C = static_cast<int>(p.clear * std::max(1.0, p.stretch_x)) + 1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (l.v[static_cast<std::size_t>(y) * w + x] == 0) continue;
            for (int dy = -C; dy <= C; ++dy)
                for (int dx = -C; dx <= C; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if (!wrap && !l.inside(nx, ny)) continue;
                    if (dist2(x, y, x + dx, y + dy) < p.clear * p.clear) blocked[l.idx(nx, ny)] = 1;
                }
        }
    struct Seed {
        int x, y;
        double r;
    };
    std::vector<Seed> seeds;
    int label = first;
    for (uint32_t cell : order) {
        if (l.v[cell] != 0 || blocked[cell]) continue;
        const int x = static_cast<int>(cell % static_cast<uint32_t>(w)), y = static_cast<int>(cell / static_cast<uint32_t>(w));
        // the seed's own distance: a stable value per cell
        const double r = p.min_dist + (p.max_dist - p.min_dist) * rng.fork(1000 + cell).uniform();
        bool ok = true;
        for (const Seed& s : seeds) {
            const double need = (r + s.r) * 0.5;
            if (dist2(x, y, s.x, s.y) < need * need) {
                ok = false;
                break;
            }
        }
        if (!ok || label >= Labels::kWall) continue;
        seeds.push_back({x, y, r});
        l.v[cell] = static_cast<uint16_t>(label++);
    }
    return label;
}

Labels growth_race(Labels l, const RaceParams& p, FeatureRng rng, bool wrap, std::vector<int32_t>* cost_io) {
    const int w = l.w, h = l.h;
    const std::size_t n = l.v.size();
    const int32_t kFar = std::numeric_limits<int32_t>::max();
    std::vector<int32_t> cost(n, kFar);
    std::vector<uint8_t> taken(n, 0);
    const bool resume = cost_io && cost_io->size() == n;

    struct Item {
        int32_t cost;
        uint32_t cell;
        uint16_t label;
    };
    const auto later = [](const Item& a, const Item& b) {
        if (a.cost != b.cost) return a.cost > b.cost;
        if (a.cell != b.cell) return a.cell > b.cell;
        return a.label > b.label;
    };
    std::priority_queue<Item, std::vector<Item>, decltype(later)> queue(later);
    for (std::size_t i = 0; i < n; ++i) {
        if (l.v[i] == 0) continue;
        taken[i] = 1;
        if (l.v[i] == Labels::kWall) continue;
        cost[i] = resume ? (*cost_io)[i] : 0;
        queue.push({cost[i], static_cast<uint32_t>(i), l.v[i]});
    }
    // the extra cost of entering a cell: a stable value per cell
    std::vector<int32_t> extra(n, 0);
    if (p.jitter > 0)
        for (std::size_t i = 0; i < n; ++i) extra[i] = rng.fork(i).below(p.jitter + 1);
    const int32_t step[3] = {p.step_x, p.step_y,
                             isqrt(static_cast<int64_t>(p.step_x) * p.step_x + static_cast<int64_t>(p.step_y) * p.step_y)};
    const int64_t limit = p.reach > 0 ? static_cast<int64_t>(p.reach) * 1024 : static_cast<int64_t>(kFar) - 1;

    while (!queue.empty()) {
        const Item it = queue.top();
        queue.pop();
        if (it.cost != cost[it.cell] || it.label != l.v[it.cell]) continue;  // overtaken since
        const int x = static_cast<int>(it.cell % static_cast<uint32_t>(w)), y = static_cast<int>(it.cell / static_cast<uint32_t>(w));
        for (int k = 0; k < 8; ++k) {
            const int nx = x + kDx[k], ny = y + kDy[k];
            if (!wrap && !l.inside(nx, ny)) continue;
            const std::size_t j = l.idx(nx, ny);
            if (taken[j]) continue;
            if (k & 1) {
                // no squeezing diagonally between two walls
                const bool shut_x = !(wrap || l.inside(nx, y)) || l.v[l.idx(nx, y)] == Labels::kWall;
                const bool shut_y = !(wrap || l.inside(x, ny)) || l.v[l.idx(x, ny)] == Labels::kWall;
                if (shut_x && shut_y) continue;
            }
            const int64_t c = static_cast<int64_t>(it.cost) + step[(k & 1) ? 2 : (kDx[k] != 0 ? 0 : 1)] + extra[j];
            if (c > limit) continue;
            if (c < cost[j] || (c == cost[j] && it.label < l.v[j])) {
                cost[j] = static_cast<int32_t>(c);
                l.v[j] = it.label;
                queue.push({cost[j], static_cast<uint32_t>(j), it.label});
            }
        }
    }

    if (p.joints) {
        // A free cell that was claimed becomes a wall when the cell to its
        // right or below belongs to another region, or when the cell to its
        // left or above is a taken cell of another region (which cannot give way).
        const Labels before = l;
        const auto differs = [&](uint16_t mine, int x, int y, bool only_taken) {
            if (!wrap && !before.inside(x, y)) return false;
            const std::size_t j = before.idx(x, y);
            if (only_taken && !taken[j]) return false;
            return Labels::region(before.v[j]) && before.v[j] != mine;
        };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                if (taken[i] || !Labels::region(before.v[i])) continue;
                const uint16_t mine = before.v[i];
                if (differs(mine, x + 1, y, false) || differs(mine, x, y + 1, false) || differs(mine, x - 1, y, true) ||
                    differs(mine, x, y - 1, true))
                    l.v[i] = Labels::kWall;
            }
        // pieces that the joints cut off from the cells their region started from become wall too
        std::vector<uint8_t> reached(n, 0);
        std::vector<uint32_t> stack;
        for (std::size_t i = 0; i < n; ++i)
            if (taken[i] && Labels::region(l.v[i])) {
                reached[i] = 1;
                stack.push_back(static_cast<uint32_t>(i));
            }
        while (!stack.empty()) {
            const uint32_t i = stack.back();
            stack.pop_back();
            const int x = static_cast<int>(i % static_cast<uint32_t>(w)), y = static_cast<int>(i / static_cast<uint32_t>(w));
            for (int k = 0; k < 8; k += 2) {
                const int nx = x + kDx[k], ny = y + kDy[k];
                if (!wrap && !l.inside(nx, ny)) continue;
                const std::size_t j = l.idx(nx, ny);
                if (reached[j] || l.v[j] != l.v[i]) continue;
                reached[j] = 1;
                stack.push_back(static_cast<uint32_t>(j));
            }
        }
        for (std::size_t i = 0; i < n; ++i)
            if (Labels::region(l.v[i]) && !reached[i]) l.v[i] = Labels::kWall;
    }
    if (cost_io) *cost_io = std::move(cost);
    return l;
}

Labels label_pieces(const Grid& g, bool wrap) {
    Labels l(g.w, g.h);
    std::vector<int> stack;
    uint16_t next = 1;
    for (int start = 0; start < g.w * g.h; ++start) {
        if (!g.v[static_cast<std::size_t>(start)]) {
            l.v[static_cast<std::size_t>(start)] = Labels::kWall;
            continue;
        }
        if (l.v[static_cast<std::size_t>(start)]) continue;
        l.v[static_cast<std::size_t>(start)] = next;
        stack.push_back(start);
        while (!stack.empty()) {
            const int at = stack.back();
            stack.pop_back();
            const int x = at % g.w, y = at / g.w;
            static const int kDx[4] = {1, -1, 0, 0}, kDy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; ++k) {
                const int nx = x + kDx[k], ny = y + kDy[k];
                if (!wrap && !g.inside(nx, ny)) continue;
                const std::size_t n = g.idx(nx, ny);
                if (!g.v[n] || l.v[n]) continue;
                l.v[n] = next;
                stack.push_back(static_cast<int>(n));
            }
        }
        next = next == Labels::kWall - 1 ? 1 : static_cast<uint16_t>(next + 1);  // labels are reused beyond 65534 pieces
    }
    return l;
}

Grid eden(Grid g, int count, FeatureRng rng, bool wrap, const Grid* allowed) {
    const std::size_t n = g.v.size();
    std::vector<uint32_t> frontier;
    std::vector<uint8_t> listed(n, 0);
    const auto consider = [&](int x, int y) {
        if (!wrap && !g.inside(x, y)) return;
        const std::size_t i = g.idx(x, y);
        if (g.v[i] || listed[i] || (allowed && !allowed->v[i])) return;
        listed[i] = 1;
        frontier.push_back(static_cast<uint32_t>(i));
    };
    const auto around = [&](int x, int y) {
        for (int k = 0; k < 8; k += 2) consider(x + kDx[k], y + kDy[k]);
    };
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x)
            if (g.v[static_cast<std::size_t>(y) * g.w + x]) around(x, y);
    for (int k = 0; k < count && !frontier.empty(); ++k) {
        const std::size_t pick = static_cast<std::size_t>(rng.below(static_cast<int>(frontier.size())));
        const uint32_t i = frontier[pick];
        frontier[pick] = frontier.back();
        frontier.pop_back();
        g.v[i] = 1;
        around(static_cast<int>(i % static_cast<uint32_t>(g.w)), static_cast<int>(i / static_cast<uint32_t>(g.w)));
    }
    return g;
}

Grid dla(Grid g, int count, FeatureRng rng, bool wrap, int drift_x, int drift_y) {
    const int w = g.w, h = g.h;
    const int max_steps = 16 * w * h;
    // thresholds (per mille) for a step east, south, west; the rest goes north
    const int east = std::clamp(250 + drift_x / 2, 0, 500);
    const int south = std::clamp(250 + drift_y / 2, 0, 500);
    const int west = 500 - east;
    const auto touches = [&](int x, int y) {
        for (int k = 0; k < 8; k += 2) {
            const int nx = x + kDx[k], ny = y + kDy[k];
            if ((wrap ? g.get(nx, ny) : g.open(nx, ny)) != 0) return true;
        }
        return false;
    };
    for (int k = 0; k < count; ++k) {
        FeatureRng r = rng.fork(static_cast<uint64_t>(k));
        int x = 0, y = 0;
        bool placed = false;
        for (int tries = 0; tries < 64 && !placed; ++tries) {
            x = r.below(w);
            y = r.below(h);
            placed = g.v[static_cast<std::size_t>(y) * w + x] == 0;
        }
        if (!placed) continue;
        for (int s = 0; s < max_steps; ++s) {
            if (touches(x, y)) {
                g.v[static_cast<std::size_t>(y) * w + x] = 1;
                break;
            }
            const int u = r.below(1000);
            int nx = x, ny = y;
            if (u < east) ++nx;
            else if (u < east + south) ++ny;
            else if (u < east + south + west) --nx;
            else --ny;
            if (wrap) {
                nx = (nx + w) % w;
                ny = (ny + h) % h;
            } else if (!g.inside(nx, ny)) {
                break;  // walked off the grid
            }
            x = nx;
            y = ny;
        }
    }
    return g;
}

// ============================================================= ornaments ==

std::vector<int> sandpile_stabilise(std::vector<int> g, int w, int h) {
    bool again = true;
    while (again) {
        again = false;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                if (g[i] < 4) continue;
                const int q = g[i] / 4;
                g[i] -= 4 * q;
                if (x > 0) g[i - 1] += q;
                if (x + 1 < w) g[i + 1] += q;
                if (y > 0) g[i - static_cast<std::size_t>(w)] += q;
                if (y + 1 < h) g[i + static_cast<std::size_t>(w)] += q;
                again = true;
            }
    }
    return g;
}

Grid sandpile_identity(int w, int h) {
    // stabilise(2m - stabilise(2m)), m being the fullest stable pile (3 everywhere)
    const std::size_t n = static_cast<std::size_t>(w) * h;
    const std::vector<int> twice(n, 6);
    const std::vector<int> settled = sandpile_stabilise(twice, w, h);
    std::vector<int> rest(n);
    for (std::size_t i = 0; i < n; ++i) rest[i] = 6 - settled[i];
    rest = sandpile_stabilise(std::move(rest), w, h);
    Grid g(w, h);
    for (std::size_t i = 0; i < n; ++i) g.v[i] = static_cast<uint8_t>(rest[i]);
    return g;
}

Grid sandpile_drop(int w, int h, int grains) {
    std::vector<int> pile(static_cast<std::size_t>(w) * h, 0);
    // an even side has no centre cell: share the grains between the cells around the centre
    const int x0 = (w - 1) / 2, x1 = w / 2, y0 = (h - 1) / 2, y1 = h / 2;
    const int cells = (x0 == x1 ? 1 : 2) * (y0 == y1 ? 1 : 2);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) pile[static_cast<std::size_t>(y) * w + x] = grains / cells;
    pile = sandpile_stabilise(std::move(pile), w, h);
    Grid g(w, h);
    for (std::size_t i = 0; i < pile.size(); ++i) g.v[i] = static_cast<uint8_t>(pile[i]);
    return g;
}

Grid rotor_router(int w, int h, int particles) {
    Grid g(w, h);
    for (int k = 0; k < particles; ++k) {
        int x = w / 2, y = h / 2;
        while (g.inside(x, y)) {
            uint8_t& c = g.v[static_cast<std::size_t>(y) * w + x];
            if (c == 0) {
                c = 1;
                break;
            }
            c = static_cast<uint8_t>(c % 4 + 1);
            x += kDx[2 * (c - 1)];
            y += kDy[2 * (c - 1)];
        }
    }
    return g;
}

Grid wireworld(Grid g, int steps, bool wrap) {
    for (int s = 0; s < steps; ++s) {
        Grid n = g;
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const uint8_t v = g.v[static_cast<std::size_t>(y) * g.w + x];
                uint8_t& out = n.v[static_cast<std::size_t>(y) * g.w + x];
                if (v == kWireHead) {
                    out = kWireTail;
                } else if (v == kWireTail) {
                    out = kWireConductor;
                } else if (v == kWireConductor) {
                    int heads = 0;
                    for (int k = 0; k < 8; ++k) heads += (wrap ? g.get(x + kDx[k], y + kDy[k]) : g.open(x + kDx[k], y + kDy[k])) == kWireHead;
                    if (heads == 1 || heads == 2) out = kWireHead;
                }
            }
        g = std::move(n);
    }
    return g;
}

Grid wire_loop(int side, int phase) {
    side = std::max(4, side & ~1);
    Grid g(side, side);
    // the cells of the loop, clockwise from the top left (the corners left out)
    std::vector<std::pair<int, int>> cells;
    for (int x = 1; x < side - 1; ++x) cells.push_back({x, 0});
    for (int y = 1; y < side - 1; ++y) cells.push_back({side - 1, y});
    for (int x = side - 2; x >= 1; --x) cells.push_back({x, side - 1});
    for (int y = side - 2; y >= 1; --y) cells.push_back({0, y});
    const int n = static_cast<int>(cells.size());
    for (const auto& c : cells) g.at(c.first, c.second) = kWireConductor;
    const int shift = ((phase % 8) + 8) % 8;
    for (int e = 0; e < n / 8; ++e) {
        const auto& head = cells[static_cast<std::size_t>((8 * e + 1 + shift) % n)];
        const auto& tail = cells[static_cast<std::size_t>((8 * e + shift) % n)];
        g.at(head.first, head.second) = kWireHead;
        g.at(tail.first, tail.second) = kWireTail;
    }
    return g;
}

Grid ant(int w, int h, const char* rule, int steps, int ants) {
    const int colours = static_cast<int>(std::strlen(rule));
    Grid g(w, h);
    if (colours == 0) return g;
    struct Ant {
        int x, y, d;  // d: 0 east, 1 south, 2 west, 3 north
    };
    const int cx = w / 2, cy = h / 2;
    std::vector<Ant> all;
    if (ants >= 4) all = {{cx, cy - 1, 0}, {cx, cy, 1}, {cx - 1, cy, 2}, {cx - 1, cy - 1, 3}};
    else all = {{cx, cy, 3}};
    for (int s = 0; s < steps; ++s)
        for (Ant& a : all) {
            uint8_t& c = g.at(a.x, a.y);
            a.d = (a.d + (rule[c] == 'R' || rule[c] == 'r' ? 1 : 3)) % 4;
            c = static_cast<uint8_t>((c + 1) % colours);
            a.x = (a.x + kDx[2 * a.d] + w) % w;
            a.y = (a.y + kDy[2 * a.d] + h) % h;
        }
    return g;
}

}  // namespace spritegen::tiles
