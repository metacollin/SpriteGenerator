// Tile generator: drawing rules shared by the materials.
//
// Every rule is local: what it does to a pixel depends on the layout within
// a few pixels (the "reach" given with each rule) and on nothing else.
#pragma once

#include <cstdint>

#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles {

// Draws a motif with its top-left corner at (x, y). map(ch, under) gives the
// ink for a motif character over the ink that is there; '.' leaves the pixel.
template <class Map>
void stamp(Canvas& c, const Motif& m, int x, int y, bool flip, Map map) {
    for (int j = 0; j < m.h; ++j)
        for (int i = 0; i < m.w; ++i) {
            const char ch = m.rows[j][flip ? m.w - 1 - i : i];
            if (ch == '.' || !c.has(x + i, y + j)) continue;
            c.set(x + i, y + j, map(ch, c.get(x + i, y + j)));
        }
}

// Blade-toothed edges: wherever a higher level lies under a lower one,
// single pixels of it reach one or two pixels up into the lower level (up to
// `reach`), never two columns side by side. Reach: `reach` pixels.
void teeth_up(Grid& level, const Grid& noise, bool wrap, int reach = 2);

// For every pixel of a region: how far it is from the region's edge, counted
// in pixels up to `cap` (1 on the edge itself), and 0 outside any region.
// Pixels belong together when they carry the same label. Reach: cap pixels.
Grid depth_in_region(const Labels& l, int cap, bool wrap);

// Lighting of raised shapes from the top left, in bands: +2 and +1 on the
// slope that faces the light, -1 and -2 on the slope that faces away, 0 on
// the flat top and outside. `depth` comes from depth_in_region with cap 2 or
// more. Reach: 1 pixel beyond that of `depth`.
int relief_tone(const Grid& depth, int x, int y, bool wrap);

}  // namespace spritegen::tiles
