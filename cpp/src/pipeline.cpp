#include "spritegen/pipeline.hpp"

#include "spritegen/eyes.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/shading.hpp"

namespace spritegen {

const SpriteModel& SpritePipeline::build(uint64_t seed, const Params& params, const Features& f_in) {
    Features f = f_in;
    f.body = resolve_body(f.body, seed);
    Archetype type;
    if (body_archetype(f.body, type)) {
        // skeleton creature: the classic generator supplies the name, palettes and hues
        gen_.generate(seed, params);
        gen_.export_model(model_);
        build_ramps(model_, f, model_.ramps);
        model_.light = f.light;
        if (build_rig(model_, f, type)) return model_;
        Features g = f;  // too small for a skeleton: a CA creature
        g.body = BodyPlan::Classic;
        return build(seed, params, g);
    }
    const bool planned = make_body_plan(f.body, seed, params.width, params.height, plan_, f.appendages);
    if (planned) {
        const GenHooks hooks = plan_.hooks();
        gen_.generate(seed, params, &hooks);
    } else {
        gen_.generate(seed, params);
    }
    gen_.export_model(model_);
    model_.body = planned ? plan_.plan : BodyPlan::Classic;
    model_.natural_anim = planned ? plan_.natural_anim : AnimStyle::Idle;
    if (planned && plan_.wings) add_wings(model_, plan_);
    if (f.style == Style::Enhanced)
        apply_enhanced_style(model_, f);
    else if (f.selective_outline())
        apply_selective_outline(model_, f);
    if (f.eyes == EyeMode::Auto)
        apply_eyes(model_, f);
    else if (f.eyes == EyeMode::None)
        remove_classic_pupils(model_);
    model_.light = f.light;
    if (f.appendages) {
        if (model_.ramps.body.empty()) build_ramps(model_, f, model_.ramps);
        add_appendages(model_, planned ? &plan_ : nullptr);
    }
    model_.rebuild_labels();
    return model_;
}

}  // namespace spritegen
