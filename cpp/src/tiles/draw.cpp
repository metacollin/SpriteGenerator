// Tile generator: drawing rules shared by the materials (see draw.hpp).
#include "spritegen/tiles/draw.hpp"

namespace spritegen::tiles {

void teeth_up(Grid& level, const Grid& noise, bool wrap, int reach) {
    const Grid before = level;
    const auto at = [&](const Grid& g, int x, int y) { return wrap ? g.get(x, y) : g.open(x, y, 0); };
    for (int y = 0; y < level.h; ++y)
        for (int x = 0; x < level.w; ++x) {
            if (!wrap && y < 2) continue;
            const uint8_t lower = before.get(x, y), upper = at(before, x, y - 1);
            if (lower <= upper) continue;
            // a tooth where this column's byte beats both neighbours': never two side by side
            const uint8_t r = at(noise, x, y);
            if (r <= at(noise, x - 1, y) || r <= at(noise, x + 1, y)) continue;
            level.at(x, y - 1) = lower;
            if (reach >= 2 && (at(noise, x, y - 1) & 1) && at(before, x, y - 2) == upper) level.at(x, y - 2) = lower;
        }
}

Grid depth_in_region(const Labels& l, int cap, bool wrap) {
    Grid d(l.w, l.h);
    const auto label = [&](int x, int y) -> uint16_t {
        if (!wrap && !l.inside(x, y)) return Labels::kWall;
        return l.get(x, y);
    };
    for (int y = 0; y < l.h; ++y)
        for (int x = 0; x < l.w; ++x) {
            const uint16_t me = l.v[static_cast<std::size_t>(y) * l.w + x];
            if (!Labels::region(me)) continue;
            // the largest diamond around the pixel that stays inside the region
            int depth = cap;
            for (int r = 1; r < cap && depth == cap; ++r)
                for (int dy = -r; dy <= r && depth == cap; ++dy) {
                    const int dx = r - (dy < 0 ? -dy : dy);
                    if (label(x + dx, y + dy) != me || label(x - dx, y + dy) != me) depth = r;
                }
            d.v[static_cast<std::size_t>(y) * l.w + x] = static_cast<uint8_t>(depth);
        }
    return d;
}

int relief_tone(const Grid& depth, int x, int y, bool wrap) {
    const auto at = [&](int xx, int yy) -> int { return wrap ? depth.get(xx, yy) : depth.open(xx, yy, 0); };
    const int here = at(x, y);
    if (here == 0) return 0;
    // the surface rises toward the bottom right where the pixel up and to the
    // left lies lower: that slope faces the light
    const int slope = here - at(x - 1, y - 1);
    if (slope > 0) return here == 1 ? 2 : 1;
    if (slope < 0) return here == 1 ? -2 : -1;
    return 0;
}

}  // namespace spritegen::tiles
