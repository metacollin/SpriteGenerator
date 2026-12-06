// Body plans: archetypes that steer the cellular automaton toward a creature
// layout (head, torso, limbs, dome, wings) while keeping its texture.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/animation.hpp"
#include "spritegen/features.hpp"
#include "spritegen/generator.hpp"

namespace spritegen {

struct SpriteModel;

// A soft shape in cell coordinates; x is measured from the mirror axis
// (|x - (W-1)/2|), so every primitive is automatically mirrored.
struct Primitive {
    enum Kind : uint8_t { Ellipse, Capsule } kind = Ellipse;
    double u0 = 0, y0 = 0;  // ellipse centre / capsule start
    double u1 = 0, y1 = 0;  // capsule end
    double rx = 1, ry = 1;  // ellipse radii / capsule radius (rx)
};

struct WingSpec {
    double shoulder_u = 0, shoulder_y = 0;  // attachment (left wing at axis - u)
    double span = 0, height = 0;            // size of the wing grid in cells
};

struct BodyPlanData {
    BodyPlan plan = BodyPlan::Classic;  // resolved (never Random)
    std::vector<Primitive> prims;
    std::vector<float> prob;  // fill probability per mirrored column (GenHooks layout)
    int half = 0, width = 0, height = 0;
    int ca_steps = 4;
    // head / torso centres (u = 0) to reconnect after the automaton
    bool bridge = false;
    double head_y = 0, torso_y = 0;
    bool wings = false;
    WingSpec wing;
    AnimStyle natural_anim = AnimStyle::Idle;

    GenHooks hooks() const;  // hooks pointing at this object
};

// Resolves `plan` (Random -> one of the archetypes) and builds the fill
// field. Below 12 cells the classic generator is used.
bool make_body_plan(BodyPlan plan, uint64_t seed, int width, int height, BodyPlanData& out);

// Adds the two wing parts of a flyer to a model.
void add_wings(SpriteModel& m, const BodyPlanData& plan);

// Membership value of the primitives at a cell (0..1); exposed for tests.
double body_plan_shape(const BodyPlanData& d, int x, int y);

}  // namespace spritegen
