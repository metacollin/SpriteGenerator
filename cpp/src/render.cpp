#include "spritegen/render.hpp"

#include <cstring>

namespace spritegen {

uint32_t Raster1x::next_stamp(std::size_t canvas_size) {
    if (stamp_.size() != canvas_size || generation_ == UINT32_MAX) {
        stamp_.assign(canvas_size, 0);
        generation_ = 0;
    }
    return ++generation_;
}

void Raster1x::render_still(const SpriteModel& m, Image& out) {
    const int iw = m.width + 2, ih = m.height + 2;
    out.resize(iw, ih);
    uint8_t* px = out.rgba.data();
    for (const Part& part : m.parts) {
        const uint32_t stamp = next_stamp(static_cast<std::size_t>(iw) * ih);
        for (const ModelCell& c : part.cells) stamp_[static_cast<std::size_t>(c.y + 1) * iw + (c.x + 1)] = stamp;
        if (part.outline) {
            for (const ModelCell& c : part.cells) {
                const std::size_t i = static_cast<std::size_t>(c.y + 1) * iw + (c.x + 1);
                const std::size_t nb[4] = {i + iw, i + 1, i - iw, i - 1};  // down, right, up, left
                for (int k = 0; k < 4; ++k) {
                    if (stamp_[nb[k]] == stamp) continue;
                    // the edge faces the light when the outline is above/left of the cell
                    const uint32_t col = (k >= 2) ? part.outline_lit : part.outline_shadow;
                    std::memcpy(px + nb[k] * 4, &col, 4);
                }
            }
        }
        for (const ModelCell& c : part.cells)
            std::memcpy(px + (static_cast<std::size_t>(c.y + 1) * iw + (c.x + 1)) * 4, &c.rgba, 4);
    }
}

}  // namespace spritegen
