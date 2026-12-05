// Enhanced style: lighting from per-part distance fields, perceptual ramps,
// markings, dithering and selective outline colours.
#pragma once

#include <cstdint>
#include <vector>

namespace spritegen {

struct SpriteModel;
struct Features;

// Squared Euclidean distance from every cell to the nearest cell with
// inside == 0 (Felzenszwalb-Huttenlocher). Exact integer values.
void edt_squared(const std::vector<uint8_t>& inside, int w, int h, std::vector<double>& out);

// Recolours a classic model in the enhanced style (needs model.classic data).
void apply_enhanced_style(SpriteModel& m, const Features& f);

// Outline colours only (selective outlines on an otherwise classic sprite).
void apply_selective_outline(SpriteModel& m, const Features& f);

}  // namespace spritegen
