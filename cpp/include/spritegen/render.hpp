// Pixel-exact (1 cell = 1 pixel) renderer for SpriteModel.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/animation.hpp"
#include "spritegen/image.hpp"
#include "spritegen/model.hpp"

namespace spritegen {

class Raster1x {
public:
    // The still sprite on the classic canvas ((width + 2) x (height + 2)).
    // For a classic model this equals SpriteGenerator::render().
    void render_still(const SpriteModel& m, Image& out);

    // One posed frame. Parts are drawn in order (stable by z). Each part's
    // cells are moved by its pose (inverse mapping from output cells, rounded
    // symmetrically about the sprite's mirror axis, so symmetric motion stays
    // pixel-symmetric), then its 1-cell outline is recomputed around the moved
    // cells and painted before the cells.
    void render(const SpriteModel& m, const FramePose& pose, const Canvas& canvas, Image& out);

private:
    struct Px {
        uint32_t idx;   // canvas pixel index
        uint32_t rgba;
    };
    std::vector<uint32_t> stamp_;
    uint32_t generation_ = 0;
    std::vector<Px> cur_;
    std::vector<uint32_t> eye_cols_, eye_grid_;
    std::vector<ChainCell> chain_cells_;
    std::vector<int> order_;
    FramePose identity_;
    uint32_t next_stamp(std::size_t canvas_size);
};

}  // namespace spritegen
