// Skin of a skeleton creature: the posed flesh of one layer as a signed
// distance field (round cones and ellipses, blended by a smooth minimum),
// its shading, and the 1x rasterization of a layer.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/eyes.hpp"
#include "spritegen/rig.hpp"

namespace spritegen {

struct SpriteModel;

struct SkinSample {
    double d = 1e30;                 // signed distance (cells, negative inside)
    double nx = 0, ny = 0, nz = 1;   // surface normal (z toward the viewer)
    Material mat = Material::Body;
    bool interior = false;           // inside a mouth cavity only
    bool core = false;               // the nearest flesh belongs to the core (torso)
    double ru = 0, ry = 0;           // rest-space position (texture coordinates)
};

// The flesh of one layer in a pose.
class SkinField {
public:
    // Poses the layer's primitives (pose.world must be filled by rig_fk).
    void pose(const Rig& rig, const RigPose& pose, int layer);
    bool empty() const { return prims_.empty() && lines_.empty(); }
    // Signed distance at a source position (u from the mirror axis, y).
    // Groups and primitives that cannot change the result are skipped, so
    // this equals the brute-force evaluation bit for bit.
    double distance(double u, double y) const { return eval(u, y, nullptr, true); }
    // Distance and surface attributes.
    void sample(double u, double y, SkinSample& out) const { out.d = eval(u, y, &out, true); }
    // Without culling (tests).
    double distance_brute(double u, double y) const { return eval(u, y, nullptr, false); }
    // Source-space bounds of the field, false if empty.
    bool bounds(double& u0, double& y0, double& u1, double& y1) const;
    // Bounds of every primitive (source space), and the reach of the smooth
    // unions: the field is positive outside all bounds grown by max_k() / 4
    // (plus max_disp()).
    template <class Fn>
    void for_each_bounds(Fn&& fn) const {
        for (const Prim& q : prims_) fn(q.u0, q.y0, q.u1, q.y1);
    }
    double max_k() const;
    // the largest organic displacement (cells): the shape may reach this far
    // beyond the primitives' bounds
    double max_disp() const { return amp_max_; }

    // Thin limbs (cones too narrow for the field): posed polylines.
    struct Line {
        double u[2], y[2];
        Material mat;
    };
    const std::vector<Line>& lines() const { return lines_; }

private:
    struct Prim {
        Flesh::Kind kind;
        Material mat;
        bool interior;
        double au, ay, bu, by;  // cone ends / ellipse centre (a)
        double r0, r1;          // cone radii / ellipse radii (along, across)
        double c, s;            // ellipse axis direction
        // round cone constants
        double bau, bay, l2, rr, a2, il2;
        double u0, y0, u1, y1;  // bounds
        double lb;              // the distance is at least lb x the gap to the bounds
        double i0, i1;          // ellipse: 1 / radii
        bool core;
        // posed and rest frames of the bone (texture coordinates), stretch
        double fu, fy, fc, fs, ru, ry, rc, rs, str;
        double amp;             // organic displacement amplitude (0: none)
    };
    struct Group {
        int first = 0, count = 0;
        bool core = false;
        double k = 1, k_blend = 1;
        double u0 = 1e30, y0 = 1e30, u1 = -1e30, y1 = -1e30;
        double lb = 1;
        double amp = 0;    // largest displacement of its primitives
        double bulge = 0;  // its smooth union can be this much below its nearest primitive
    };
    std::vector<Prim> prims_;
    std::vector<Group> groups_;  // the core first (if any)
    std::vector<int> interior_;  // interior primitives (indices into prims_)
    std::vector<Line> lines_;
    const SkinTexture* tex_ = nullptr;
    double amp_max_ = 0;
    double eval(double u, double y, SkinSample* attr, bool cull) const;
};

// Colour of a skin sample: the enhanced style's light model, quantized to the
// ramp of the material (after the markings); the far layer is darker. The
// organic texture adds the automaton pattern; `dither` applies the ordered
// dither in rest space (1x only).
uint32_t skin_color(const SpriteModel& m, const SkinSample& s, int layer, bool dither = false);

// Cells of one skin layer in a frame (model cell coordinates, may lie
// outside the sprite box): coverage at cell centres plus thin lines, a
// cleanup of single specks and pinholes, shading, and the eye stamps.
struct SkinCell {
    int16_t x, y;
    uint32_t rgba;
};
class SkinRaster {
public:
    void render(const SpriteModel& m, const RigPose& pose, const std::vector<EyeState>& eyes, int layer,
                std::vector<SkinCell>& out);

private:
    SkinField field_;
    std::vector<uint8_t> cover_, cover2_, near_;
    std::vector<int> index_;
    std::vector<uint8_t> line_mat_;
    std::vector<uint32_t> eye_cols_;
    std::vector<std::pair<int, int>> line_cells_;
};

// Forward map of a pose (source -> output) and its inverse; the root move
// is applied exactly when there is no squash.
void rig_to_output(const Rig& r, const RigPose& p, double su, double sy, double& ou, double& oy);
void rig_to_source(const Rig& r, const RigPose& p, double ou, double oy, double& su, double& sy);

}  // namespace spritegen
