// Skeleton creatures: a random skeleton (bones) with smooth flesh (round
// cones and ellipses blended by a smooth minimum), posed by drivers every
// frame and drawn as skin layers (far, body, near).
//
// Coordinates are cells: u is measured from the sprite's mirror axis
// ((width - 1) / 2), y points down. Angles are in turns.
//
// Mirror twins (front and top views): a right-hand bone (side +1) stores the
// same parameters as its left twin; forward kinematics negates its angles
// and across offsets, so a pose with equal left / right angles gives exactly
// mirrored geometry (rotations are multiplied as (cos, sin) pairs from
// detmath::sincos_sym, and conjugate angles give conjugate products).
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/cell.hpp"
#include "spritegen/features.hpp"

namespace spritegen {

struct SpriteModel;

enum class Archetype : uint8_t { Humanoid, Quadruped, Serpent, Fish, Bird, Plant, Spider };
const char* archetype_name(Archetype a);
// The body plan of an archetype and back (rig body plans only).
BodyPlan archetype_body(Archetype a);
bool body_archetype(BodyPlan b, Archetype& out);

enum class Material : uint8_t { Body, Belly, Accent, Keratin, Hole };

// World transform of a posed bone: origin, direction (c, s) of its x axis,
// and its (stretched) length.
struct BoneXf {
    double u = 0, y = 0, c = 1, s = 0, len = 0;
};

// Bone::ox of a bone that starts at the end of its parent.
constexpr double kBoneEnd = -1e300;

struct Bone {
    int16_t parent = -1;  // bones are stored parents first
    int16_t twin = -1;    // mirror twin (symmetric views)
    int8_t side = 0;      // -1 left / far, 0 centre, +1 right / near (+1 twins are mirrored by FK)
    uint8_t tag = 0;      // archetype role (rig_*.cpp)
    double rest = 0;      // rest angle relative to the parent (the root's is absolute)
    double len = 0;       // cells
    double ox = 0, oy = 0;  // origin in the parent's frame (along, across; kBoneEnd: the parent's end);
                            // the root's is (u, y)
};

struct Flesh {
    enum Kind : uint8_t { Cone, Ellipse } kind = Cone;
    int16_t bone = 0;
    int16_t group = 0;      // index into Rig::groups
    Material mat = Material::Body;
    bool interior = false;  // mouth cavity: fills gaps, flesh is drawn over it
    bool thin = false;      // too thin for the field: drawn as a 1-cell line (cones)
    double t0 = 0, t1 = 1;  // along the bone, as fractions of its length (ellipse: centre at t0)
    double off = 0;         // across the bone (cells; + is the bone's left-hand normal)
    double r0 = 1, r1 = 1;  // cone radii at t0 / t1; ellipse radii along / across
    double angle = 0;       // ellipse rotation relative to the bone
};

// Primitives of a group are blended with each other (k); a limb group is
// blended only with its layer's core (k_blend), never with other limbs.
struct FleshGroup {
    int8_t layer = 0;  // -1 far, 0 body, +1 near
    bool core = false;
    double k = 1, k_blend = 1;
};

struct RigEye {
    int16_t bone = -1;
    double lu = 0, lv = 0;  // position in the bone's frame (along, across)
    double radius = 1;      // cells (genome units until the rig is fitted)
    int8_t layer = 0;
    int16_t eye = -1;               // index into SpriteModel::eyes
    std::vector<ModelCell> stamp;   // the eye's cells at rest (model cells)
    double rest_u = 0, rest_y = 0;  // rest position (cells, u from the axis)
};

// A limb the drivers move (legs and arms: 2-bone IK plus an end bone).
struct RigLimb {
    enum Kind : uint8_t { Leg, Arm, Tail } kind = Leg;
    int8_t side = -1;                     // -1 left / far, +1 right / near
    int16_t bone[4] = {-1, -1, -1, -1};   // root to tip
    int n = 0;
    double phase = 0;   // gait phase (turns)
    double bend = 1;    // knee / elbow side for IK (+1: toward +u in left-hand geometry)
    double foot_u = 0;  // legs: rest foot position (left-hand geometry, cells)
};

// Surface texture of a skeleton creature, in rest space (it moves with the
// bones). Symmetric views look everything up at |u|, so it is mirrored.
struct SkinTexture {
    bool organic = false;   // lumpy silhouette and the automaton pattern
    bool symmetric = false;
    uint64_t seed = 0;
    double freq = 1.0 / 3.5;  // value noise frequency (per cell)
    // automaton patterns: one sample per cell (detail) and per 2 cells (spots)
    int gu0 = 0, gy0 = 0, gw = 0, gh = 0;
    std::vector<float> fine, coarse;
    Markings markings = Markings::None;
    double belly_u = 0, belly_y = 0, belly_a = 1, belly_b = 1;  // belly ellipse (axis aligned)
    double stripe_len = 5;
    bool dither = false;
    double ground_y = 0;  // the displacement fades out toward the soles
    // pattern bits (0 / 1) at a rest position
    bool detail_bit(double u, double y) const;
    bool spot_bit(double u, double y) const;
    // value noise in [-1, 1] at a rest position (2 octaves)
    double noise(double u, double y) const;
    // the noise lattices (64 x 64, periodic) of the two octaves
    std::vector<float> lattice[2];
    void build_lattice();
};

struct Rig {
    Archetype type = Archetype::Humanoid;
    View view = View::Side;
    bool symmetric = false;  // front / top views: mirror twins
    bool organic = false;
    uint8_t variant = 0;
    uint8_t attack = 0;      // attack style of the archetype
    std::vector<Bone> bones;
    std::vector<Flesh> flesh;
    std::vector<FleshGroup> groups;
    std::vector<RigEye> eyes;
    std::vector<RigLimb> limbs;
    SkinTexture tex;
    std::vector<BoneXf> rest;  // fitted rest pose (texture space)
    // where a belly marking goes: an ellipse on a bone (along t, across off)
    struct Belly {
        int bone = -1;
        double t = 0.5, off = 0, ra = 0, rb = 0;
    } belly;
    double reserve_w = 0, reserve_h = 0;  // room kept free by the fit for motion (genome units)
    double ground_y = 0;     // y of the ground line (soles)
    double height = 0;       // fitted height (cells)
    double unit = 1;         // cells per genome unit (the fit scale)
    int part[3] = {-1, -1, -1};  // model part of the far / body / near layer (-1: none)

    bool empty() const { return bones.empty(); }
    void clear();
};

// A frame's skeleton pose.
struct RigPose {
    std::vector<double> angle;    // per bone, added to the rest angle (left-hand convention for twins)
    std::vector<double> stretch;  // per bone length factor (empty: 1)
    // output = squash(source) + root: the squash scales by (sx, sy) about
    // (0, ground); root offsets are whole cells at 1x, so an integer root
    // move shifts the frame exactly
    double root_du = 0, root_dy = 0;
    double sx = 1, sy = 1;
    std::vector<BoneXf> world;  // filled by rig_fk
};

// Forward kinematics: fills pose.world (angles / stretch may be shorter than
// the bone list; missing entries mean rest).
void rig_fk(const Rig& rig, RigPose& pose);

// Builds a skeleton creature of the archetype into a model exported by the
// classic generator (name, palettes and hues are kept): genome, view, fit
// into width x height, skin parts and eyes. Returns false if the sprite is
// too small (under 20 x 20) and leaves the model unchanged.
bool build_rig(SpriteModel& m, const Features& f, Archetype type);

// The natural view of an archetype and whether it supports a view.
View default_view(Archetype a);
bool supports_view(Archetype a, View v);

}  // namespace spritegen
