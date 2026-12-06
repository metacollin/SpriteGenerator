// SpriteModel: a renderer-independent description of a generated sprite.
//
// SpriteGenerator::export_model() fills it from the classic pipeline; feature
// passes (palettes, lighting, eyes, appendages, ...) then edit it, and the
// renderers (Raster1x, RasterHD) draw it, optionally animated.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/eyes.hpp"
#include "spritegen/features.hpp"
#include "spritegen/image.hpp"
#include "spritegen/palette.hpp"

namespace spritegen {

struct Vec2 {
    float x = 0, y = 0;
};

// Inclusive cell bounds; empty when x1 < x0.
struct Box {
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    bool empty() const { return x1 < x0; }
    int w() const { return x1 - x0 + 1; }
    int h() const { return y1 - y0 + 1; }
};

enum class PartKind : uint8_t { Body, Hole, Chain, Wing };
enum class HoleRole : uint8_t { Cavity, Eye, Mouth };

struct ModelCell {
    static constexpr uint8_t kClassicPupil = 1;  // darkened by the classic eye effect

    int16_t x, y;
    uint32_t rgba;     // colour as drawn (classic: incl. eye darkening)
    float shade = 0;   // lighting value 0..1 (enhanced style)
    uint8_t ramp = 0;  // palette ramp (enhanced style)
    uint8_t flags = 0;
};

enum class AppendageKind : uint8_t { Leg, Antenna, Horn, Tentacle };

// A jointed appendage drawn from its pose every frame. The geometry is stored
// for the left-hand version (u < 0, measured from the mirror axis); chains on
// the right are drawn as exact mirror images of that geometry.
struct ChainDesc {
    AppendageKind kind = AppendageKind::Leg;
    int part = -1;       // the Chain part that draws it
    int parent = -1;     // body part it is attached to (moves with it)
    int side = -1;       // -1 left, +1 right (mirrored)
    double root_u = 0, root_y = 0;  // attachment, inside the parent
    int n = 2;                      // segments (1..4)
    double len[4] = {0, 0, 0, 0};   // segment lengths (cells)
    double rad[5] = {0.5, 0.5, 0.5, 0.5, 0.5};  // radius at each joint
    double rest[4] = {0, 0, 0, 0};  // rest direction of each segment (turns; y points down)
    double phase = 0;               // gait / wave phase offset (turns)
    double ground_y = 0;            // legs: where the feet stand
    bool behind = false;            // quadruped back legs: shorter, further back
};

struct ChainPose {
    double angle[4] = {0, 0, 0, 0};  // direction of each segment (turns), left-hand geometry
    double len_scale[4] = {1, 1, 1, 1};
    double root_du = 0, root_dy = 0;  // root displacement (follows the parent)
};

struct ChainCell {
    int16_t x, y;
    uint32_t rgba;
};

struct Part {
    PartKind kind = PartKind::Body;
    HoleRole role = HoleRole::Cavity;
    int8_t z = 0;                // -1 behind, 0 normal, +1 in front (stable order)
    bool outline = true;         // draw a 1-cell outline around the part
    bool classic_eye = false;    // classic darkened-centre eye hole
    int16_t classic_layer = -1;  // index in the classic draw order (-1: added)
    int16_t parent = -1;         // part this one moves with (holes, attachments)
    int16_t twin = -1;           // mirror-image part (itself if self-symmetric)
    int16_t eye = -1;            // index into SpriteModel::eyes (later)
    int16_t chain = -1;          // index into SpriteModel::chains (later)
    int lifetime = 0;            // classic animation phase (GroupDrawer start_time)
    int arr_size = 0;            // classic group size incl. outline entries
    std::vector<ModelCell> cells;
    Box box;
    Vec2 centroid, pivot;
    uint32_t outline_lit = 0xFF000000u;     // outline facing the light
    uint32_t outline_shadow = 0xFF000000u;  // outline elsewhere

    // Resets everything but keeps the capacity of `cells`.
    void reset();
};

// Data of the classic pipeline that later passes reuse.
struct ClassicInfo {
    std::vector<Color> scheme, eye_scheme;
    int32_t noise_seed[2] = {0, 0};
    int max_col = 0;      // largest mirrored column index
    int field1_cols = 0;  // field1 covers col_x in [-1, max_col + 1], y in [-1, H]
    std::vector<float> field1;
    std::vector<int> col_x;  // mirrored column per x

    float field1_at(int cx, int y) const {
        return field1[static_cast<std::size_t>(y + 1) * field1_cols + (cx + 1)];
    }
};

struct SpriteModel {
    int width = 0, height = 0;
    uint64_t seed = 0;
    std::string name;
    bool outline = true;
    std::vector<Part> parts;  // draw order
    int main_body = -1;       // largest body part
    ClassicInfo classic;
    // Per cell (y * width + x): index of the body/hole part owning it, or -1,
    // and that cell's colour. Wings and chains are not in the grid (they may
    // overlap the body); the renderer uses their own cells.
    std::vector<int16_t> label;
    std::vector<uint32_t> cell_rgba;
    // Outline directions that face the light (bit k: 0 down, 1 right, 2 up,
    // 3 left of the cell); those use Part::outline_lit.
    uint8_t outline_lit_dirs = (1u << 2) | (1u << 3);
    Ramps ramps;  // enhanced style palettes (empty for classic models)
    BodyPlan body = BodyPlan::Classic;          // resolved body plan
    AnimStyle natural_anim = AnimStyle::Idle;   // what --anim auto uses
    std::vector<EyeDesc> eyes;
    std::vector<ChainDesc> chains;
    Light light = Light::TopLeft;
    double wing_shoulder = 0, wing_span = 0;  // flyers: wing root distance from the axis, span

    // Recomputes `label` and `cell_rgba` from the parts' cells.
    void rebuild_labels();
    // Recomputes boxes, centroids, main body, twins, hole parents and pivots.
    void compute_relations();
    // Sorted list of every colour the model can draw (cells and outlines).
    void palette(std::vector<uint32_t>& out) const;  // includes eye blink colours
    // Colour of a fill pixel under a hurt flash (FramePose::flash): 1 white
    // (the glint colour), 2 the accent ramp shade of the same brightness.
    uint32_t flash_color(uint32_t rgba, int flash) const;
    uint32_t rgba_at(int x, int y) const { return cell_rgba[static_cast<std::size_t>(y) * width + x]; }
    int label_at(int x, int y) const {
        return (x < 0 || y < 0 || x >= width || y >= height) ? -1 : label[static_cast<std::size_t>(y) * width + x];
    }
};

}  // namespace spritegen
