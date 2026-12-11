#include "spritegen/tiles/preview.hpp"

#include <algorithm>
#include <vector>

namespace spritegen::tiles {

Image swatch(const Ctx& c, const Palette& pal, int mat, int n, int fixed_variant, int frame) {
    Image img;
    img.resize(c.T * n, c.T * n);
    Fill v[kVariants];
    for (int k = 0; k < kVariants; ++k) v[k] = kFillFn[mat](c, k, frame);
    for (int ty = 0; ty < n; ++ty)
        for (int tx = 0; tx < n; ++tx) {
            const int k = fixed_variant >= 0 ? fixed_variant
                                             : pick_variant(c.seed * 977 + static_cast<uint64_t>(ty) * 131 + tx);
            for (int y = 0; y < c.T; ++y)
                for (int x = 0; x < c.T; ++x) img.set(tx * c.T + x, ty * c.T + y, pal.ramp[mat][v[k].get(x, y)]);
        }
    return img;
}

Image corner_sheet(TileSet& ts, int lo, int hi, uint32_t backdrop) {
    const int T = ts.c.T;
    Image img;
    img.resize(4 * (T + 1) + 1, 4 * (T + 1) + 1);
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) img.set(x, y, 0xFF30262Au);
    for (int b = 0; b < 16; ++b) {
        TileKey k;
        for (int i = 0; i < 4; ++i) k.c[i] = static_cast<uint8_t>((b >> i) & 1 ? hi : lo);
        k.variant = 0;
        k.frame = 0;
        const Image& t = ts.tile(k).img;
        for (int y = 0; y < T; ++y)
            for (int x = 0; x < T; ++x) {
                const uint32_t col = t.get(x, y);
                img.set(1 + (b % 4) * (T + 1) + x, 1 + (b / 4) * (T + 1) + y, (col >> 24) ? col : backdrop);
            }
    }
    return img;
}

double orphan_share(const Fill& f) {
    int orphans = 0;
    for (int y = 0; y < f.T; ++y)
        for (int x = 0; x < f.T; ++x) {
            bool alone = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if ((dx || dy) && f.get(x + dx, y + dy) == f.get(x, y)) alone = false;
            orphans += alone;
        }
    return static_cast<double>(orphans) / (f.T * f.T);
}

int count_colors(const Image& img) {
    std::vector<uint32_t> v;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) v.push_back(img.get(x, y));
    std::sort(v.begin(), v.end());
    return static_cast<int>(std::unique(v.begin(), v.end()) - v.begin());
}

}  // namespace spritegen::tiles
