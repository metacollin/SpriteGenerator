// SpritePipeline: classic generator + feature passes -> SpriteModel.
#pragma once

#include <cstdint>

#include "spritegen/anatomy.hpp"
#include "spritegen/features.hpp"
#include "spritegen/generator.hpp"
#include "spritegen/model.hpp"

namespace spritegen {

class SpritePipeline {
public:
    // Generates the sprite for `seed` and applies the requested features.
    // The returned model stays valid until the next build().
    const SpriteModel& build(uint64_t seed, const Params& params, const Features& features);

    const SpriteGenerator& generator() const { return gen_; }
    SpriteModel& model() { return model_; }

private:
    SpriteGenerator gen_;
    SpriteModel model_;
    BodyPlanData plan_;
};

}  // namespace spritegen
