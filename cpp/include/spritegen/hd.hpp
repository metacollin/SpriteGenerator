// HD re-render: draws a SpriteModel at N times the resolution from smooth
// distance fields instead of magnifying pixels, so outlines are round and
// motion is sub-pixel smooth ("in-between" positions at high resolution).
// Only colours of the model's palette are used.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/animation.hpp"
#include "spritegen/image.hpp"
#include "spritegen/model.hpp"

namespace spritegen {

enum class HdColor : uint8_t { Auto, Vote, Shade, Cells };
bool parse_hd_color(const char* s, HdColor& out);

struct HdSpec {
    int scale = 8;          // output pixels per cell
    float outline = 1.0f;   // outline width in cells
    HdColor color = HdColor::Auto;  // auto: shade for enhanced models, vote otherwise
    bool aa = false;        // anti-aliased (partially transparent) silhouette edge
};

class RasterHD {
public:
    // Precomputes the distance fields and colours of every part (once per sprite).
    void prepare(const SpriteModel& m, const HdSpec& spec);
    // Renders one posed frame; canvas is the 1x canvas (the output is scale times larger).
    // const: frames can be rendered in parallel.
    void render(const SpriteModel& m, const FramePose& pose, const Canvas& canvas, Image& out) const;

private:
    struct PartRaster {
        int x0 = 0, y0 = 0;  // cell of the raster's first sample column / row (padded box)
        int cw = 0, ch = 0;  // size in cells
        int w = 0, h = 0;    // size in HD samples (cells * scale)
        std::vector<float> sd;      // signed distance in cells (negative inside)
        std::vector<uint32_t> col;  // fill colour
        bool valid = false;
    };
    HdSpec spec_;
    std::vector<PartRaster> parts_;
    double sample_sd(const PartRaster& r, double x, double y) const;
    template <class Fill, class Outline>
    void render_skin(const SpriteModel& m, const FramePose& pose, const Canvas& cv, const Part& part, Image& out,
                     Fill& put_fill, Outline& put_outline, double ow_max) const;
    uint32_t sample_col(const PartRaster& r, double x, double y) const;
};

}  // namespace spritegen
