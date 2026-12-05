#include "spritegen/pipeline.hpp"

#include "spritegen/eyes.hpp"
#include "spritegen/shading.hpp"

namespace spritegen {

const SpriteModel& SpritePipeline::build(uint64_t seed, const Params& params, const Features& f) {
    gen_.generate(seed, params);
    gen_.export_model(model_);
    if (f.style == Style::Enhanced)
        apply_enhanced_style(model_, f);
    else if (f.selective_outline())
        apply_selective_outline(model_, f);
    if (f.eyes == EyeMode::Auto)
        apply_eyes(model_, f);
    else if (f.eyes == EyeMode::None)
        remove_classic_pupils(model_);
    model_.rebuild_labels();
    return model_;
}

}  // namespace spritegen
