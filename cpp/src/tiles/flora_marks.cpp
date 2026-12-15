// Tile generator: plants as records (see flora.hpp): the marks on a body or a
// part, in a colour of their own.
//
// Where a mark has a layout, an automaton decides it, laid over the surface
// that carries it (round it and along it, in pixels; on a mass or a tier, over
// its picture): streaks by the streak automaton, bands by an elementary rule
// (where its cells are set after a few steps, a band runs round), spots by a
// majority rule run a few steps over a random field, veins by aggregation
// from its foot. Rings, ribs and scales lie at even steps. Thorns are short
// spikes on the outline of what carries them. On small tiles a mark is drawn
// simpler: its cells are larger, so that it has fewer, larger features.
#include <algorithm>
#include <cmath>
#include <vector>

#include "flora_internal.hpp"
#include "spritegen/tiles/automata.hpp"

namespace spritegen::tiles::detail {

Grid mark_layout(const PlantMark& m, int w, int h, const Scale& S, FeatureRng r) {
    Grid g(std::max(1, w), std::max(1, h));
    const int cell = std::max(2, S.px(3));  // (a cell of a layout: two pixels at least)
    switch (m.kind) {
        case MarkKind::streaks: {
            StreakParams sp;
            sp.start = std::min(0.6, 0.12 + 0.02 * m.count);
            sp.keep = 0.9;
            sp.wander = 0.12;
            sp.split = 0.03;
            sp.birth = 0.02;
            // (on small tiles a streak every other column at most)
            const int across = std::max(1, w / (S.small() ? 2 : 1));
            const Grid lines = streaks(across, h, sp, r, true);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) g.at(x, y) = lines.get(std::min(across - 1, x / (S.small() ? 2 : 1)), y);
            break;
        }
        case MarkKind::rings: {
            const int n = m.count > 0 ? m.count : std::max(1, h / std::max(4, S.px(9)));
            const double step = static_cast<double>(h) / (n + 1);
            const int thick = step >= 6 && !S.small() ? 2 : 1;
            for (int k = 1; k <= n; ++k) {
                const int y0 = static_cast<int>(std::lround(step * k)) - thick / 2;
                for (int y = y0; y < y0 + thick; ++y)
                    if (y >= 0 && y < h)
                        for (int x = 0; x < w; ++x) g.at(x, y) = 1;
            }
            break;
        }
        case MarkKind::ribs: {
            const int n = m.count > 0 ? m.count : std::max(3, w / std::max(3, S.px(6)));
            const double step = static_cast<double>(w) / n;
            for (int k = 0; k < n; ++k) {
                const int x = static_cast<int>(std::floor(step * k)) % w;
                for (int y = 0; y < h; ++y) g.at(x, y) = 1;
            }
            break;
        }
        case MarkKind::bands: {
            // an elementary rule decides which of the cells along it are set: a band runs round each
            static const int kRules[4] = {30, 90, 150, 110};
            const int rule = kRules[r.below(4)];
            const int size = std::max(cell, S.px(4));
            const int cells = std::max(4, h / size + 1);
            std::vector<uint8_t> row(static_cast<std::size_t>(cells), 0);
            for (std::size_t k = 0; k < row.size(); ++k) row[k] = r.fork(k).chance(0.35) ? 1 : 0;
            const int steps = 2 + (m.count > 0 ? m.count % 5 : 2);
            for (int k = 0; k < steps; ++k) row = elementary_step(row, rule);
            // (no band where two would run together: a band is one cell, with a gap after it)
            for (std::size_t k = 1; k < row.size(); ++k)
                if (row[k] && row[k - 1]) row[k] = 0;
            for (int y = 0; y < h; ++y)
                if (row[static_cast<std::size_t>(std::min(cells - 1, y / size))])
                    for (int x = 0; x < w; ++x) g.at(x, y) = 1;
            break;
        }
        case MarkKind::spots: {
            // seeds some cells apart, each grown by a step of a rule that lets a cell be born beside one, then rounded by
            // a majority rule: small round spots (a few merged into a blot where seeds lay close)
            const int sc = std::max(1, S.px(2));
            const int cw = std::max(2, w / sc + 1), ch = std::max(2, h / sc + 1);
            const double density = std::clamp(0.05 + 0.006 * m.count, 0.03, 0.3);
            Grid field = life_like(random_grid(cw, ch, density, r), life_rule("B1/S012345678"), 1, true);
            field = life_like(field, life_rule("B5678/S45678"), 1, true);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) g.at(x, y) = field.get(std::min(cw - 1, x / sc), std::min(ch - 1, y / sc));
            break;
        }
        case MarkKind::scales: {
            // rows of scales, each row half a scale along: the lower edge of each a U
            const int sw = std::max(4, S.px(m.count > 0 ? std::clamp(48 / m.count, 6, 14) : 8)), sh = std::max(3, S.px(6));
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const int row = y / sh, cy = y % sh;
                    const int cx = (x + (row % 2) * (sw / 2)) % sw;
                    g.at(x, y) = (cy == sh - 1 && cx > 0 && cx < sw - 1) || (cx == 0 && cy >= sh - 2) ? 1 : 0;
                }
            break;
        }
        case MarkKind::veins: {
            // aggregation from its foot: walkers stick where they touch, so the lines branch toward where they come from
            const int step = S.small() ? 2 : 1;
            const int cw = std::max(3, w / step), ch = std::max(3, h / step);
            Grid seed(cw, ch);
            const int roots = m.count > 0 ? std::min(cw, m.count) : std::max(1, cw / 6);
            for (int k = 0; k < roots; ++k) seed.at(std::min(cw - 1, (2 * k + 1) * cw / (2 * roots)), 0) = 1;
            const Grid grown = dla(seed, std::max(4, cw * ch / 9), r, true, 0, -120);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) g.at(x, y) = grown.get(std::min(cw - 1, x / step), std::min(ch - 1, y / step));
            break;
        }
        default: break;
    }
    return g;
}

void thorns(const Scale& S, Sprite& s, Layer& L, int16_t whose, const PlantMark& m, FeatureRng r) {
    // the outline of what is `whose`: its pixels beside one that is empty, with the way out
    struct Edge {
        int x, y, dx, dy;
    };
    std::vector<Edge> edges;
    long sx = 0, sy = 0, count = 0;
    for (int y = 0; y < L.h; ++y)
        for (int x = 0; x < L.w; ++x)
            if (s.solid(x, y) && L.who[L.idx(x, y)] == whose) sx += x, sy += y, ++count;
    if (count == 0) return;
    const double mx = static_cast<double>(sx) / count, my = static_cast<double>(sy) / count;
    for (int y = 0; y < L.h; ++y)
        for (int x = 0; x < L.w; ++x) {
            if (!s.solid(x, y) || L.who[L.idx(x, y)] != whose) continue;
            int dx = 0, dy = 0;
            static const int kWays[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& w : kWays)
                if (!s.solid(x + w[0], y + w[1])) dx += w[0], dy += w[1];
            if (dx == 0 && dy == 0) continue;
            // (out, away from its middle: not into a gap of its own)
            if ((x - mx) * dx + (y - my) * dy < 0) continue;
            edges.push_back({x, y, dx > 0 ? 1 : (dx < 0 ? -1 : 0), dy > 0 ? 1 : (dy < 0 ? -1 : 0)});
        }
    if (edges.empty()) return;
    // so many along the outline, at even steps from a place the seed says; their length: a pixel on small tiles, two on large
    const int n = m.count > 0 ? m.count : std::max(3, static_cast<int>(edges.size()) / std::max(3, S.px(7)));
    const int every = std::max(1, static_cast<int>(edges.size()) / std::max(1, n));
    const int start = r.below(every);
    const int len = S.small() ? 1 : (S.T >= 32 ? 2 : 1);
    const RoleRamps rr = role_ramps(m.role);
    for (std::size_t k = static_cast<std::size_t>(start); k < edges.size(); k += static_cast<std::size_t>(every)) {
        const Edge& e = edges[k];
        for (int q = 1; q <= len; ++q) {
            const int x = e.x + e.dx * q, y = e.y + e.dy * q;
            if (!L.inside(x, y) || x < 2 || y < 2 || x >= L.w - 2 || y >= L.h - 2 || s.solid(x, y)) break;
            s.put(x, y, Ink{q == len ? rr.shade : rr.plain, static_cast<uint8_t>(q == len ? 3 : 4), kCrisp});
            L.who[L.idx(x, y)] = whose;
            L.marked.at(x, y) = 1;
        }
    }
}

}  // namespace spritegen::tiles::detail
