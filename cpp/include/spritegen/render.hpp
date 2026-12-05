// Pixel-exact (1 cell = 1 pixel) renderer for SpriteModel.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/model.hpp"

namespace spritegen {

class Raster1x {
public:
    // The still sprite on the classic canvas ((width + 2) x (height + 2), one
    // pixel of room for the outline). Parts are drawn in order; each part
    // paints its 1-cell outline (4-neighbours outside the part) and then its
    // cells. For a classic model this equals SpriteGenerator::render().
    void render_still(const SpriteModel& m, Image& out);

private:
    std::vector<uint32_t> stamp_;
    uint32_t generation_ = 0;
    uint32_t next_stamp(std::size_t canvas_size);
};

}  // namespace spritegen
