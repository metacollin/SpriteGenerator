// Tile generator: corner tiles.
//
// A tile is defined by the layer (priority index of a material) at its four
// corners: 0 TL, 1 TR, 2 BL, 3 BR. Inside the border band everything is
// canonical: the layer is that of the nearest corner. Only the interior is
// free, so any two tiles that agree on the corners of a shared edge join.
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/core.hpp"

namespace spritegen::tiles {

struct LayerDef {
    int mat = 0;
    bool organic = true;     // ragged edge (natural) or straight (built)
    double edge_amp = 0.22;  // how far a ragged edge wanders
    int edge_cell = 4;       // size of its wobbles in pixels
    int rim_dark = 1;        // shade of its edge pixels facing away from the light (-1: none)
    int rim_lit = -1;        // shade of its edge pixels facing the light (-1: none)
    bool shadow = true;      // darkens the lower material beside its shaded edges
    bool foam = false;       // as the lower material: its pixels beside a higher one turn to foam
    bool trim = false;       // a second rim line inside the first (kerbs, floor frames)
    // side view
    int rim_under = 0;       // shade of edge pixels with air below
    int rim_soft = -1;       // shade of edge pixels against a lower solid (-1: none)
    bool cap = false;        // grass grows on its surfaces that face up
    int thin = 0;            // > 0: a beam this many pixels to each side of the grid line (platforms)
};

struct TileKey {
    uint8_t c[4] = {0, 0, 0, 0};
    uint8_t variant = 0, frame = 0;
    uint32_t id() const {
        return c[0] | (c[1] << 4) | (c[2] << 8) | (c[3] << 12) | (variant << 16) | (frame << 20);
    }
};

inline int corner_of(const Ctx& c, int x, int y) { return (x < c.T / 2 ? 0 : 1) + (y < c.T / 2 ? 0 : 2); }

// Canonical cover of a layer at (x, y), which may lie up to a band outside
// the tile: the nearest corner decides. A thin layer only covers a beam
// around the horizontal grid line through that corner.
bool canon_cover(const Ctx& c, const LayerDef& L, int bits, int x, int y);

// Where a layer covers the tile, for the corner pattern `bits` (bit i: corner i has it).
std::vector<uint8_t> layer_mask(const Ctx& c, int bits, const LayerDef& L, FeatureRng rng);

struct TileData {
    std::vector<uint8_t> layer;  // per pixel
    std::vector<uint8_t> shade;  // fill shade before rims
    std::vector<uint8_t> final_shade;
    std::vector<uint8_t> deco;   // decorations drawn inside the tile: 0 none, else cap shade + 1
    Image img;
};

struct TileSet {
    Ctx c;
    Palette pal;
    std::vector<LayerDef> stack;  // by priority; layer 0 is the base
    std::map<uint32_t, TileData> tiles;
    std::map<uint32_t, Fill> fills;

    const Fill& fill(int mat, int variant, int frame);

    // Rims: what the edge between two layers looks like. `at(dx, dy)` gives the
    // layer of a neighbour (within 2 pixels: the band is 2 wide).
    template <class At>
    uint8_t rim(int layer, uint8_t shade, uint64_t h, At at) const {
        const int up = at(0, -1), down = at(0, 1), left = at(-1, 0), right = at(1, 0);
        const LayerDef& L = stack[layer];
        if (c.side) {
            // light from above: lit tops, dark undersides, outlined sides
            const auto air = [&](int l) { return stack[l].mat == kAir; };
            int pick = -1;
            if (up < layer) pick = air(up) ? L.rim_lit : L.rim_soft;
            else if (down < layer) pick = air(down) ? L.rim_under : L.rim_soft;
            else if (left < layer || right < layer) pick = air(std::min(left, right)) ? L.rim_dark : L.rim_soft;
            return pick >= 0 ? static_cast<uint8_t>(pick) : shade;
        }
        if (down < layer || right < layer) {
            if (L.rim_dark >= 0) return static_cast<uint8_t>(L.rim_dark);
        } else if (up < layer || left < layer) {
            if (L.rim_lit >= 0) return static_cast<uint8_t>(L.rim_lit);
        } else if (L.trim) {
            // second ring: lit on the sides facing the light, shaded on the others
            if (at(0, 2) < layer || at(2, 0) < layer || at(1, 1) < layer) return 2;
            if (at(0, -2) < layer || at(-2, 0) < layer || at(-1, -1) < layer || at(1, -1) < layer || at(-1, 1) < layer) return 4;
        }
        const int hi = std::max(std::max(up, down), std::max(left, right));
        if (hi > layer) {
            if (L.foam) return (mix64(h) & 3) ? 5 : 4;  // broken foam line
            if ((up > layer && stack[up].shadow) || (left > layer && stack[left].shadow))
                return static_cast<uint8_t>(shade >= 3 ? 2 : 1);  // one step down, never the darkest
        }
        return shade;
    }

    // Grass on the surfaces of capped layers that face up. Drawn inside the
    // tile only; its teeth and blades follow patterns that repeat every tile,
    // so the cap runs on unbroken across tile edges.
    template <class LayerAt>
    void grass_cap(const TileKey& key, TileData& t, LayerAt layer_at) const {
        (void)key;
        const int T = c.T;
        for (int x = 0; x < T; ++x) {
            const uint64_t hx = mix64(c.seed * 0x9E3779B97F4A7C15ULL + static_cast<uint64_t>(x) + 77);
            const uint64_t hx1 = mix64(c.seed * 0x9E3779B97F4A7C15ULL + static_cast<uint64_t>(wrapi(x - 1, T)) + 77);
            // depth of the turf: mostly 3, with drips two pixels wide here and there
            const int depth = (3 + ((hx % 5 == 0 || hx1 % 5 == 0) ? 1 : 0) + ((hx % 11) == 0 ? 1 : 0)) * c.S;
            const int blade = static_cast<int>((hx >> 8) % 4 == 0 ? 2 : ((hx >> 8) % 4 == 1 ? 1 : 0)) * c.S;
            for (int y = 0; y < T; ++y) {
                const int l = t.layer[static_cast<std::size_t>(y) * T + x];
                if (!stack[l].cap || stack[layer_at(x, y - 1)].mat != kAir) continue;
                for (int k = 0; k < depth && y + k < T; ++k) {
                    const std::size_t i = static_cast<std::size_t>(y + k) * T + x;
                    if (t.layer[i] != l) break;
                    // from the top: light, base, base-dark, and a dark line against the soil
                    const int sh = k == 0 ? 4 : (k == depth - 1 ? 1 : (k < (depth + 1) / 2 ? 3 : 2));
                    t.deco[i] = static_cast<uint8_t>(sh + 1);
                }
                for (int b = 1; b <= blade && y - b >= 0; ++b) {
                    const std::size_t i = static_cast<std::size_t>(y - b) * T + x;
                    if (stack[t.layer[i]].mat != kAir) break;
                    t.deco[i] = static_cast<uint8_t>(4 + 1);
                }
            }
        }
    }

    const TileData& tile(const TileKey& key);
};

}  // namespace spritegen::tiles
