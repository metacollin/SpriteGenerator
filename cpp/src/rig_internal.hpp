// Shared by the rig builder (rig.cpp) and the archetypes (rig_*.cpp).
#pragma once

#include <cstdint>
#include <initializer_list>

#include "spritegen/animation.hpp"
#include "spritegen/clips.hpp"
#include "spritegen/rig.hpp"
#include "spritegen/rng.hpp"

namespace spritegen {

// Builds a rig in genome units (the creature is about 1 unit tall);
// build_rig then scales and places it.
class RigBuilder {
public:
    explicit RigBuilder(Rig& r) : r_(r) {}
    // A bone; by default it starts at the end of its parent. The root's (ox, oy) is (u, y).
    int bone(int parent, double rest, double len, uint8_t tag, int side = 0, double ox = kBoneEnd, double oy = 0);
    int group(int layer, bool core, double k, double k_blend = 1.0);
    void cone(int bone, int group, double t0, double t1, double r0, double r1, double off = 0,
              Material mat = Material::Body);
    void ellipse(int bone, int group, double t, double ra, double rc, double off = 0, double angle = 0,
                 Material mat = Material::Body);
    void interior(int bone, int group, double t0, double t1, double r0, double r1, double off = 0);
    int limb(RigLimb::Kind kind, int side, std::initializer_list<int> bones, double phase, double bend);
    // Symmetric views: adds the mirror twin of every left (side -1) bone with
    // its flesh, groups and limbs. Returns false if the core breaks the
    // symmetry rules (core flesh only on centre bones, on the axis).
    bool mirror_pairs();
    Rig& rig() { return r_; }

private:
    Rig& r_;
};

// Inputs of a rig driver for one frame.
struct RigDrive {
    ClipKind clip = ClipKind::Idle;
    bool loop = true;
    const Clock* clock = nullptr;  // loops
    int frame = 0;
    double tau = 0;  // one-shots
    Controls ctl;    // one-shots
    double gain = 1;
    double jump = 0;  // jump height (cells)
};

// Places a foot target (output space) into source space under the pose's
// root move and squash.
void output_to_source(const Rig& r, const RigPose& p, double ou, double oy, double& su, double& sy);

// Two-bone IK for a limb (bones 0 and 1), in the limb's left-hand geometry:
// sets the pose angles so the end of bone 1 reaches (tu, ty) (source space,
// actual geometry). Bone 2 (foot / hand), if any, gets the absolute angle
// `end_angle` (left-hand geometry) when `keep_end` is set.
void limb_ik(const Rig& r, const RigLimb& limb, RigPose& p, double tu, double ty, bool keep_end, double end_angle);
// The same with a prescribed absolute angle (left-hand geometry) for bone 2
// of a 4-bone limb (hind legs: the metatarsus); bone 3 gets `end_angle`.
void limb_ik4(const Rig& r, const RigLimb& limb, RigPose& p, double tu, double ty, bool keep_end, double end_angle,
              bool prescribe, double mid_angle);

// Rest world transforms (cached per rig by the caller).
void rest_pose(const Rig& r, RigPose& p);

// Texture of a fitted rig (rest pose, automaton patterns, markings).
void build_texture(SpriteModel& m, const Features& f);

// The driver of the rig's archetype.
void drive_rig(const SpriteModel& m, const RigDrive& in, RigPose& out);
void rig_contact_phases(const Rig& r, std::vector<double>& phases);

// Archetypes.
void build_humanoid(RigBuilder& b, uint64_t seed, View view, const Features& f);
void build_quadruped(RigBuilder& b, uint64_t seed, View view, const Features& f);
void drive_quadruped(const SpriteModel& m, const RigDrive& in, RigPose& out);
void quadruped_contacts(const Rig& r, std::vector<double>& phases);
void build_serpent(RigBuilder& b, uint64_t seed, View view, const Features& f);
void build_fish(RigBuilder& b, uint64_t seed, View view, const Features& f);
void drive_serpent(const SpriteModel& m, const RigDrive& in, RigPose& out);
void drive_fish(const SpriteModel& m, const RigDrive& in, RigPose& out);
void serpent_contacts(const Rig& r, std::vector<double>& phases);
void build_bird(RigBuilder& b, uint64_t seed, View view, const Features& f);
void build_spider(RigBuilder& b, uint64_t seed, View view, const Features& f);
void drive_bird(const SpriteModel& m, const RigDrive& in, RigPose& out);
void drive_spider(const SpriteModel& m, const RigDrive& in, RigPose& out);
void bird_contacts(const Rig& r, std::vector<double>& phases);
void spider_contacts(const Rig& r, std::vector<double>& phases);
void build_plant(RigBuilder& b, uint64_t seed, View view, const Features& f);
// Freeform: a shape grown by a cellular automaton, rigged from its ridges.
void build_freeform(RigBuilder& b, uint64_t seed, View view, const Features& f);
void drive_freeform(const SpriteModel& m, const RigDrive& in, RigPose& out);
void freeform_contacts(const Rig& r, std::vector<double>& phases);
void drive_plant(const SpriteModel& m, const RigDrive& in, RigPose& out);
void plant_contacts(const Rig& r, std::vector<double>& phases);
void drive_humanoid(const SpriteModel& m, const RigDrive& in, RigPose& out);
// Loop events: gait phases (turns) at which a foot touches down.
void humanoid_contacts(const Rig& r, std::vector<double>& phases);

}  // namespace spritegen
