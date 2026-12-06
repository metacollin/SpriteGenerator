// Skin of a skeleton creature: the posed flesh of one layer as a signed
// distance field (round cones and ellipses, blended by a smooth minimum),
// its shading, and the 1x rasterization of a layer.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/rig.hpp"

namespace spritegen {

struct SpriteModel;

struct SkinSample {
    double d = 1e30;        // signed distance (cells, negative inside)
    Material mat = Material::Body;
    bool interior = false;  // inside a mouth cavity only
    bool core = false;      // the nearest flesh belongs to the core (torso)
    int16_t group = -1;     // the group of the nearest flesh (Rig::groups)
    double ru = 0, ry = 0;  // rest-space position (texture coordinates)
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
        int16_t group;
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

// Edges of a cell: the directions without covered neighbours.
enum SkinEdge : uint8_t { kEdgeDown = 1, kEdgeRight = 2, kEdgeUp = 4, kEdgeLeft = 8 };

// Colour of a skin sample, as the original generator colours its cells: the
// noise field of the rest position picks a palette entry, edges (no covered
// neighbour, or one of another body part) above and beside are lit and
// those below are shaded, and a highlight marks where the palette changes a
// lot. Parts can shift along the palette or take the second (accent)
// palette; keratin, accents and mouths use the second palette; the far
// layer is darker.
uint32_t skin_color(const SpriteModel& m, const SkinSample& s, int layer, uint8_t edges);

// Cells of one skin layer in a frame (model cell coordinates, may lie
// outside the sprite box): coverage at cell centres plus thin lines, a
// cleanup of single specks and pinholes, and the colours.
struct SkinCell {
    int16_t x, y;
    uint32_t rgba;
};
class SkinRaster {
public:
    void render(const SpriteModel& m, const RigPose& pose, int layer, std::vector<SkinCell>& out);
    // The coverage alone (render() does this first). Returns false if the
    // layer is empty. Afterwards field() is the posed layer. source_grid:
    // cells of the creature's own frame (before the root move and squash;
    // HD keeps its edges on them, so they move with the creature).
    bool cover(const SpriteModel& m, const RigPose& pose, int layer, bool source_grid = false);
    // After cover(): samples every covered cell (sample()) and notes which
    // body part (flesh group) it belongs to, so that edges() also lights and
    // shades the seams between parts, as the original does between blobs.
    void sample_cells(const SpriteModel& m, const RigPose& pose, bool source_grid = false);
    const SkinField& field() const { return field_; }
    // Cells (sprite columns / rows, before the canvas offset).
    bool covered(int x, int y) const {
        return x >= x0_ && y >= y0_ && x < x0_ + gw_ && y < y0_ + gh_ &&
               cover2_[static_cast<std::size_t>(y - y0_) * gw_ + (x - x0_)];
    }
    // the edges of a covered cell (SkinEdge flags): uncovered neighbours, and
    // after sample_cells() neighbours of another part
    uint8_t edges(int x, int y) const {
        const int g = part_of(x, y);
        const auto open = [&](int xx, int yy) { return !covered(xx, yy) || part_of(xx, yy) != g; };
        return static_cast<uint8_t>((open(x, y + 1) ? kEdgeDown : 0) | (open(x + 1, y) ? kEdgeRight : 0) |
                                    (open(x, y - 1) ? kEdgeUp : 0) | (open(x - 1, y) ? kEdgeLeft : 0));
    }
    // the sample of a covered cell (after sample_cells())
    const SkinSample& sample(int x, int y) const {
        return samples_[static_cast<std::size_t>(y - y0_) * gw_ + (x - x0_)];
    }
    // the material of a thin-limb cell, or 0xFF
    uint8_t line_mat(int x, int y) const {
        return x >= x0_ && y >= y0_ && x < x0_ + gw_ && y < y0_ + gh_
                   ? line_mat_[static_cast<std::size_t>(y - y0_) * gw_ + (x - x0_)]
                   : uint8_t{0xFF};
    }

private:
    int part_of(int x, int y) const {
        return parts_.empty() || x < x0_ || y < y0_ || x >= x0_ + gw_ || y >= y0_ + gh_
                   ? 0
                   : parts_[static_cast<std::size_t>(y - y0_) * gw_ + (x - x0_)];
    }
    SkinField field_;
    std::vector<uint8_t> cover_, cover2_, near_;
    std::vector<uint8_t> line_mat_;
    std::vector<std::pair<int, int>> line_cells_;
    std::vector<SkinSample> samples_;
    std::vector<int16_t> parts_;  // per cell: flesh group + 1 (0: none / not sampled)
    int x0_ = 0, y0_ = 0, gw_ = 0, gh_ = 0;
};

// Forward map of a pose (source -> output) and its inverse; the root move
// is applied exactly when there is no squash.
void rig_to_output(const Rig& r, const RigPose& p, double su, double sy, double& ou, double& oy);
void rig_to_source(const Rig& r, const RigPose& p, double ou, double oy, double& su, double& sy);

}  // namespace spritegen
