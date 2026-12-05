#include "spritegen/pipeline.hpp"

#include "spritegen/shading.hpp"

namespace spritegen {

const SpriteModel& SpritePipeline::build(uint64_t seed, const Params& params, const Features& f) {
    gen_.generate(seed, params);
    gen_.export_model(model_);
    if (f.style == Style::Enhanced)
        apply_enhanced_style(model_, f);
    else if (f.selective_outline())
        apply_selective_outline(model_, f);
    model_.rebuild_labels();
    return model_;
}

}  // namespace spritegen
