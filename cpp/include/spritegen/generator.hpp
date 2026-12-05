// C++ port of the procedural cellular-automata sprite generator.
//
// The pipeline mirrors the GDScript original step for step (and consumes the
// random number stream in the same order), so a given seed yields the same
// sprite and name as the Godot version:
//
//   seed -> random symmetric map + random walks   (MapGenerator.gd)
//        -> 4 cellular-automata steps            (CellularAutomata.gd)
//        -> two cosine palettes                  (ColorSchemeGenerator.gd)
//        -> flood fill + noise based shading     (ColorFiller.gd)
//        -> group filtering / eyes / draw order  (GroupDrawer.gd, CellDrawer.gd)
//        -> name                                 (NameGenerator.gd)
//
// A SpriteGenerator owns all scratch memory and is reused across calls; use
// one instance per thread.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/noise.hpp"
#include "spritegen/random.hpp"

namespace spritegen {

struct Params {
    int width = 45;     // sprite width in cells   (GUI default 45, range 10..128)
    int height = 45;    // sprite height in cells
    int colors = 12;    // palette size (the GUI always uses 12)
    bool outline = true;
};

struct SpriteModel;

// Opt-in hooks into the classic pipeline (used by body plans). With no hooks
// the pipeline is exactly the classic one.
struct GenHooks {
    // Probability that a cell starts filled, per mirrored column x in
    // [0, ceil(W/2)) and row y: fill_prob[y * ceil(W/2) + x]. nullptr keeps
    // the classic 0.52. The classic random draws are made either way.
    const float* fill_prob = nullptr;
    float boost_threshold = 0.3f;  // centre-column boost only where p > this
    float walk_threshold = 0.2f;   // random-walk cells only where p > this
    int ca_steps = 4;
    // Called after the cellular automaton with the zero-padded map
    // (1 = filled, index (y + 1) * pitch + (x + 1)).
    void (*post_ca)(void* ctx, uint8_t* map, int pitch, int width, int height) = nullptr;
    void* ctx = nullptr;
};

class SpriteGenerator {
public:
    // One drawn piece of the sprite (a CellDrawer in the original).
    struct LayerInfo {
        int lifetime;  // animation phase offset
        bool eye;
        bool negative;  // a hole inside the body rather than a body part
    };

    // Runs the full pipeline. Afterwards name() and the render functions refer
    // to this sprite.
    void generate(uint64_t seed, const Params& params);
    void generate(uint64_t seed, const Params& params, const GenHooks* hooks);

    // Describes the generated sprite as a SpriteModel (parts in draw order,
    // cells with their classic colours, palettes, noise lattice, ...).
    void export_model(SpriteModel& out) const;

    const std::string& name() const { return name_; }
    const Params& params() const { return params_; }

    // Size of a still image: (width + 2) x (height + 2), matching the original
    // PNG export (one pixel of room for the outline on each side).
    int image_width() const { return params_.width + 2; }
    int image_height() const { return params_.height + 2; }

    // Pixel-perfect still image on a transparent background, identical to the
    // Godot "Export" button output.
    void render(Image& out) const;

    // One frame of the idle animation: every body part bobs vertically by
    // round(sin(lifetime + 2*pi*frame/frames) * amplitude) pixels, like the
    // original preview. The canvas is enlarged by ceil(amplitude) on top and
    // bottom.
    void render_frame(Image& out, int frame, int frames, float amplitude) const;

    // All frames side by side in one horizontal strip.
    void render_strip(Image& out, int frames, float amplitude) const;

    // Draw-order description, mostly for tests / tooling.
    std::vector<LayerInfo> layers() const;

    // Cellular automaton result (row-major, width*height, 1 = filled).
    std::vector<uint8_t> cell_map() const;

private:
    struct Cell {
        int16_t x, y;
        uint32_t rgba;  // final 8-bit colour (darkened for eye pupils)
        Color color;    // shaded colour before quantization
        bool dark = false;  // darkened as an eye pupil
    };
    struct Group {
        uint32_t cell_begin = 0, cell_end = 0;        // into cells_
        uint32_t outline_begin = 0, outline_end = 0;  // into outlines_
        int arr_size = 0;  // cells + outline entries ("arr.size()" in GDScript)
        int64_t sum_x = 0, sum_y = 0;  // of all arr entries (eye centre)
        bool valid = true;             // negative groups: not touching the border
        bool has_start = false;
        int start_time = 0;
    };
    struct Layer {
        uint32_t group;
        bool negative;
        bool eye;
        int lifetime;
    };
    struct Pos {
        int16_t x, y;
    };

    void generate_map();
    void run_automaton();
    void generate_scheme(std::vector<Color>& out);
    void compute_noise_fields();
    void precompute_shading();
    template <bool Negative>
    void flood_fill(const uint8_t* map, std::vector<Group>& groups);
    template <bool Negative>
    Color shade(int x, int y, bool right, bool left, bool down, bool up) const;
    void build_layers();
    void apply_eye(const Group& g);
    void generate_name();

    std::size_t idx(int x, int y) const {
        return static_cast<std::size_t>(y + 1) * pitch_ + static_cast<std::size_t>(x + 1);
    }

    template <typename Fn>
    void for_each_layer_pixel(const Layer& layer, Fn&& fn) const;

    Params params_;
    uint64_t seed_ = 0;
    const GenHooks* hooks_ = nullptr;  // only during generate()
    GodotRandom rng_;
    OpenSimplexNoise noise_, noise2_;
    int32_t noise_seed_[2] = {0, 0};

    int pitch_ = 0;               // width + 2 (zero padding around the map)
    std::vector<uint8_t> map_;    // padded positive map
    std::vector<uint8_t> tmp_;    // CA double buffer / negative map
    std::vector<uint8_t> visited_;
    std::vector<uint32_t> stack_;

    std::vector<Color> scheme_, eye_scheme_;

    // Noise fields sampled at the integer lattice used by the colouring step.
    int max_col_ = 0;   // ceil((width - 1) / 2)
    int n1_cols_ = 0;   // columns of field1: col_x in [-1, max_col + 1]
    std::vector<float> field1_;  // noise  at (col_x, y), y in [-1, height]
    std::vector<float> field2_;  // noise2 at (col_x, y), col_x in [0, max_col], y in [0, height)
    std::vector<float> qx_, qy_;  // batched query coordinates
    struct Shading {
        double n, n2;   // pow(|noise|, 1.5) * 3 for both noise fields
        bool contrast;  // neighbouring palette entries differ strongly
    };
    std::vector<Shading> shading_;  // per (col_x, y), col_x in [0, max_col]

    std::vector<Group> groups_, negative_groups_;
    std::vector<Cell> cells_;    // first n_cells_ entries are in use
    std::vector<Pos> outlines_;  // first n_outlines_ entries are in use
    uint32_t n_cells_ = 0, n_outlines_ = 0;
    std::vector<int> col_x_;     // mirrored column index per x
    std::vector<Layer> layers_;
    std::vector<uint8_t> touch_mask_;

    std::string name_;
};

// Generates a name from the RNG stream (NameGenerator.gd). Exposed for tests.
std::string generate_name(GodotRandom& rng);

}  // namespace spritegen
