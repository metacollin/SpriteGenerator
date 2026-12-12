// Tile generator: layouts (see layout.hpp).
#include "spritegen/tiles/layout.hpp"

#include <algorithm>

namespace spritegen::tiles {

TorusLayout::TorusLayout(int w, int h, uint64_t seed, int tile) : seed_(seed) {
    w_ = w;
    h_ = h;
    wrap_ = true;
    tile_ = tile;
}

FeatureRng TorusLayout::rng(uint64_t key) const { return FeatureRng(seed_, salt("tile_layout")).fork(key); }

Grid TorusLayout::blobs(uint64_t key, const LifeRule& rule, double density, int steps) {
    return life_like(random_grid(w_, h_, density, rng(key)), rule, steps, true);
}

Grid TorusLayout::pattern(uint64_t key, const TuringParams& p, double density, int steps) {
    return activator_inhibitor(random_grid(w_, h_, density, rng(key)), p, steps, true);
}

Stones TorusLayout::stones(uint64_t key, const SeedParams& s, const RaceParams& r) {
    Stones out;
    Labels seeds(w_, h_);
    const FeatureRng base = rng(key);
    const int next = scatter_seeds(seeds, s, 1, base.fork(1), true);
    out.id.assign(static_cast<std::size_t>(next), 0);
    out.home_x.assign(static_cast<std::size_t>(next), 0);
    out.home_y.assign(static_cast<std::size_t>(next), 0);
    for (std::size_t i = 0; i < seeds.v.size(); ++i)
        if (seeds.v[i]) {
            out.id[seeds.v[i]] = base.fork(1000 + i).next();
            out.home_x[seeds.v[i]] = static_cast<int>(i % static_cast<std::size_t>(w_));
            out.home_y[seeds.v[i]] = static_cast<int>(i / static_cast<std::size_t>(w_));
        }
    out.labels = growth_race(std::move(seeds), r, base.fork(2), true);
    return out;
}

std::vector<Spot> TorusLayout::spots(uint64_t key, double min_dist, int, int) {
    Labels seeds(w_, h_);
    SeedParams s;
    s.min_dist = s.max_dist = min_dist;
    const FeatureRng base = rng(key);
    scatter_seeds(seeds, s, 1, base.fork(1), true);
    std::vector<Spot> out;
    for (std::size_t i = 0; i < seeds.v.size(); ++i)
        if (seeds.v[i])
            out.push_back({static_cast<int>(i % static_cast<std::size_t>(w_)), static_cast<int>(i / static_cast<std::size_t>(w_)), base.fork(1000 + i).next(), 2});
    std::sort(out.begin(), out.end(), [](const Spot& a, const Spot& b) { return a.id < b.id; });
    return out;
}

Grid TorusLayout::noise(uint64_t key) {
    Grid g(w_, h_);
    FeatureRng r = rng(key);
    for (auto& c : g.v) c = static_cast<uint8_t>(r.next() >> 56);
    return g;
}

uint64_t TorusLayout::box_id(uint64_t key, int x, int y, int, int) {
    const uint64_t px = static_cast<uint64_t>(((x % w_) + w_) % w_), py = static_cast<uint64_t>(((y % h_) + h_) % h_);
    return rng(key).fork(py * static_cast<uint64_t>(w_) + px).next();
}

}  // namespace spritegen::tiles
