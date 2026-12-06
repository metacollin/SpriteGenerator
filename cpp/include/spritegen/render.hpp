// Pixel-exact (1 cell = 1 pixel) renderer for SpriteModel.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/animation.hpp"
#include "spritegen/image.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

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
    std::vector<Px> cur_;  // cells of the part being drawn
    uint32_t cur_stamp_ = 0;
    int cur_w_ = 0, cur_h_ = 0;
    std::vector<uint32_t> eye_cols_, eye_grid_;
    std::vector<ChainCell> chain_cells_;
    SkinRaster skin_;
    std::vector<SkinCell> skin_cells_;
    RigPose rest_rig_;
    std::vector<int> order_;
    FramePose identity_;
    uint32_t next_stamp(std::size_t canvas_size);

    // Starts collecting the cells of a part on a canvas.
    void begin_part(const Canvas& cv);
    // Adds a cell at canvas pixel (x, y) unless it is outside the canvas or
    // already taken by this part (the first colour wins).
    void put(int x, int y, uint32_t rgba) {
        if (x < 0 || y < 0 || x >= cur_w_ || y >= cur_h_) return;
        const uint32_t k = static_cast<uint32_t>(y) * cur_w_ + x;
        if (stamp_[k] == cur_stamp_) return;
        stamp_[k] = cur_stamp_;
        cur_.push_back(Px{k, rgba});
    }
    // Collects the posed cells of a cell part (body, hole, eye, wing).
    void collect_cells(const SpriteModel& m, int part, const FramePose& pose, const PartPose& pp, const Canvas& cv);
    // Draws the collected cells: the part's outline around them (lit and
    // shadow colours), then the cells themselves (recoloured by a flash).
    void flush_part(const SpriteModel& m, const Part& part, uint8_t* px, int flash = 0);
};

}  // namespace spritegen
