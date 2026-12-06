#include "spritegen/generator.hpp"
#include "spritegen/animation.hpp"
#include "spritegen/model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace spritegen {

namespace {

// Cellular automaton constants (CellularAutomata.gd)
constexpr int kBirthLimit = 5;
constexpr int kDeathLimit = 4;
constexpr int kSteps = 4;

inline uint8_t to8(float v) {
    // A Godot RGBA8 render target stores round(clamp(v, 0, 1) * 255).
    const double c = std::clamp(static_cast<double>(v), 0.0, 1.0);
    // c * 255 has at most 32 significant bits, so adding 0.5 is exact and
    // truncation equals round-half-away-from-zero (std::round).
    return static_cast<uint8_t>(c * 255.0 + 0.5);
}

inline uint32_t pack(const Color& c) {
    return static_cast<uint32_t>(to8(c.r)) | (static_cast<uint32_t>(to8(c.g)) << 8) |
           (static_cast<uint32_t>(to8(c.b)) << 16) | (static_cast<uint32_t>(to8(c.a)) << 24);
}

constexpr uint32_t kBlack = 0xFF000000u;  // Color(0, 0, 0, 1), little-endian RGBA

inline uint32_t pack_xy(int x, int y) {
    return (static_cast<uint32_t>(x) << 16) | static_cast<uint32_t>(y);
}

inline Color darkened(Color c, float amount) {
    c.r = c.r * (1.0f - amount);
    c.g = c.g * (1.0f - amount);
    c.b = c.b * (1.0f - amount);
    return c;
}

}  // namespace

// ---------------------------------------------------------------------------
// Pipeline

void SpriteGenerator::generate(uint64_t seed, const Params& params) { generate(seed, params, nullptr); }

void SpriteGenerator::generate(uint64_t seed, const Params& params, const GenHooks* hooks) {
    hooks_ = hooks;
    seed_ = seed;
    if (params.width < 1 || params.height < 1 || params.width > 16000 || params.height > 16000)
        throw std::invalid_argument("sprite size out of range");
    if (params.colors < 2) throw std::invalid_argument("need at least 2 colors");
    params_ = params;
    pitch_ = params.width + 2;

    rng_.set_seed(seed);       // SpriteGenerator.get_sprite: seed(sd)
    generate_map();            // MapGenerator.generate_new
    run_automaton();           // CellularAutomata.do_steps
    if (hooks_ && hooks_->post_ca) hooks_->post_ca(hooks_->ctx, map_.data(), pitch_, params_.width, params_.height);
    generate_scheme(scheme_);  // ColorSchemeGenerator, body palette
    generate_scheme(eye_scheme_);  // ... and the palette for holes / eyes

    // ColorFiller.fill_colors
    noise_.octaves = 5;
    noise_.period = 30.0f;
    noise_.persistence = 0.4f;
    noise_.lacunarity = 3.0f;
    noise2_.octaves = 3;
    noise2_.period = 40.0f;
    noise2_.persistence = 0.4f;
    noise2_.lacunarity = 3.0f;
    noise_seed_[0] = static_cast<int32_t>(rng_.randi());
    noise_.set_seed(noise_seed_[0]);
    noise_seed_[1] = static_cast<int32_t>(rng_.randi());
    noise2_.set_seed(noise_seed_[1]);
    compute_noise_fields();
    precompute_shading();

    // every cell is visited once; each adds at most 4 outline entries
    // (+ slack for the unconditional writes past the end)
    const std::size_t n_all = static_cast<std::size_t>(params_.width) * params_.height;
    if (cells_.size() < n_all + 1) cells_.resize(n_all + 1);
    if (outlines_.size() < 4 * n_all + 4) outlines_.resize(4 * n_all + 4);
    if (stack_.size() < n_all + 4) stack_.resize(n_all + 4);
    n_cells_ = n_outlines_ = 0;
    groups_.clear();
    negative_groups_.clear();
    flood_fill<false>(map_.data(), groups_);

    // negative map: inverted inside, still "out of bounds" (0) in the padding
    const int W = params_.width, H = params_.height;
    tmp_.assign(map_.size(), 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) tmp_[idx(x, y)] = map_[idx(x, y)] ? 0 : 1;
    flood_fill<true>(tmp_.data(), negative_groups_);

    build_layers();   // GroupDrawer._ready
    generate_name();  // GUI.gd calls NameGenerator right after get_sprite
    hooks_ = nullptr;
}

// MapGenerator.gd
void SpriteGenerator::generate_map() {
    const int W = params_.width, H = params_.height;
    map_.assign(static_cast<std::size_t>(pitch_) * (H + 2), 0);

    const int half = static_cast<int>(std::ceil(W * 0.5));
    const int center = static_cast<int>(std::floor(W * 0.5));
    // Optional body-plan field (GenHooks). Every classic random draw is still
    // made, in the same order, so the RNG stream (palettes, noise seeds, name)
    // is unaffected; only the decisions change.
    const float* fp = hooks_ ? hooks_->fill_prob : nullptr;
    for (int x = 0; x < half; ++x) {
        const int mx = W - x - 1;
        for (int y = 0; y < H; ++y) {
            const double r = rng_.rand_range(0.0, 1.0);
            const float p = fp ? fp[static_cast<std::size_t>(y) * half + x] : 0.0f;
            bool v = fp ? r > 1.0 - p : r > 0.48;  // rand_bool(0.48)
            // Close to the centre: higher chance to fill, so the sprite tends
            // to be connected in the middle.
            const double to_center = (std::fabs(y - H * 0.5) * 2.0) / H;
            if (x == center - 1 || x == center - 2) {
                if (rng_.rand_range(0.0, 0.4) > to_center && (!fp || p > hooks_->boost_threshold)) v = true;
            }
            map_[idx(x, y)] = v;
            map_[idx(mx, y)] = v;
        }
    }

    for (int walk = 0; walk < 2; ++walk) {
        int64_t px = rng_.randi() % static_cast<int64_t>(W);
        int64_t py = rng_.randi() % static_cast<int64_t>(H);
        for (int i = 0; i < 100; ++i) {
            if (px >= 0 && px < W && py >= 0 && py < H) {
                const int cx = static_cast<int>(px < half ? px : W - 1 - px);
                if (!fp || fp[static_cast<std::size_t>(py) * half + cx] > hooks_->walk_threshold) {
                    map_[idx(static_cast<int>(px), static_cast<int>(py))] = 1;
                    map_[idx(static_cast<int>(W - px - 1), static_cast<int>(py))] = 1;
                }
            }
            px += static_cast<int64_t>(rng_.randi() % 3) - 1;
            py += static_cast<int64_t>(rng_.randi() % 3) - 1;
        }
    }
}

// CellularAutomata.gd. The map is zero padded, so out-of-bounds neighbours
// count as empty; every step is a branch-free byte loop over the whole padded
// buffer, which the compiler vectorizes (64 cells per AVX-512 instruction).
void SpriteGenerator::run_automaton() {
    const int H = params_.height;
    const std::ptrdiff_t P = pitch_;
    tmp_.assign(map_.size(), 0);
    const std::ptrdiff_t begin = P + 1;
    const std::ptrdiff_t end = P * (H + 1) - 1;
    const int steps = hooks_ ? hooks_->ca_steps : kSteps;
    for (int step = 0; step < steps; ++step) {
        const uint8_t* __restrict a = map_.data();
        uint8_t* __restrict b = tmp_.data();
        for (std::ptrdiff_t i = begin; i < end; ++i) {
            const uint8_t n = static_cast<uint8_t>(a[i - P - 1] + a[i - P] + a[i - P + 1] + a[i - 1] +
                                                   a[i + 1] + a[i + P - 1] + a[i + P] + a[i + P + 1]);
            const uint8_t alive = a[i];
            b[i] = static_cast<uint8_t>((alive & (n >= kDeathLimit)) |
                                        ((alive ^ 1) & (n > kBirthLimit)));
        }
        // restore the zero padding columns that the flat loop wrote into
        for (int y = 1; y <= H; ++y) {
            b[y * P] = 0;
            b[y * P + P - 1] = 0;
        }
        map_.swap(tmp_);
    }
}

// ColorSchemeGenerator.gd -- https://www.iquilezles.org/www/articles/palettes/palettes.htm
void SpriteGenerator::generate_scheme(std::vector<Color>& out) {
    // Vector3 components are 32-bit floats in Godot 3.
    auto rv = [&](double lo, double hi) {
        std::array<float, 3> v{};
        for (float& c : v) c = static_cast<float>(rng_.rand_range(lo, hi));
        return v;
    };
    const auto a = rv(0.0, 0.5);
    const auto b = rv(0.1, 0.6);
    const auto c = rv(0.15, 0.8);
    const auto d = rv(0.0, 1.0);

    const int n_colors = params_.colors;
    const double n = static_cast<double>(n_colors - 1.0);
    out.resize(n_colors);
    for (int i = 0; i < n_colors; ++i) {
        const double t = i / n;
        float v[3];
        for (int k = 0; k < 3; ++k)
            v[k] = static_cast<float>((a[k] + b[k] * std::cos(6.28318 * (c[k] * t + d[k]))) + t * 0.8);
        out[i] = Color{v[0], v[1], v[2], 1.0f};
    }
}

// Every cell (body or hole) samples the noise at (col_x, y) where col_x is the
// mirrored distance from the centre column; the edge-contrast test also
// samples the 4 neighbours of that point. Evaluate everything once, batched,
// instead of 7 fractal-noise calls per cell.
void SpriteGenerator::compute_noise_fields() {
    const int W = params_.width, H = params_.height;
    max_col_ = static_cast<int>(std::ceil(std::fabs(0 - (W - 1) * 0.5)));
    // col_x = ceil(abs(pos.x - (map.size() - 1) * 0.5)): mirrored column
    col_x_.resize(W);
    for (int x = 0; x < W; ++x) col_x_[x] = static_cast<int>(std::ceil(std::fabs(x - (W - 1) * 0.5)));
    n1_cols_ = max_col_ + 3;

    const std::size_t n1 = static_cast<std::size_t>(n1_cols_) * (H + 2);
    qx_.resize(n1);
    qy_.resize(n1);
    std::size_t k = 0;
    for (int y = -1; y <= H; ++y)
        for (int cx = -1; cx <= max_col_ + 1; ++cx, ++k) {
            qx_[k] = static_cast<float>(cx);
            qy_[k] = static_cast<float>(y);
        }
    field1_.resize(n1);
    noise_.get_noise_2d_batch(qx_.data(), qy_.data(), field1_.data(), n1);

    const std::size_t n2 = static_cast<std::size_t>(max_col_ + 1) * H;
    qx_.resize(n2);
    qy_.resize(n2);
    k = 0;
    for (int y = 0; y < H; ++y)
        for (int cx = 0; cx <= max_col_; ++cx, ++k) {
            qx_[k] = static_cast<float>(cx);
            qy_[k] = static_cast<float>(y);
        }
    field2_.resize(n2);
    noise2_.get_noise_2d_batch(qx_.data(), qy_.data(), field2_.data(), n2);
}

// The parts of ColorFiller._get_color that depend only on (col_x, y): both
// noise magnitudes and the "palette changes a lot here" test. Every body cell
// and its mirror image share them, so compute each once.
void SpriteGenerator::precompute_shading() {
    const int H = params_.height;
    const int n_colors = params_.colors;
    const int cols = max_col_ + 1;
    shading_.resize(static_cast<std::size_t>(cols) * H);
    auto f1 = [&](int c, int yy) -> double {
        return field1_[static_cast<std::size_t>(yy + 1) * n1_cols_ + (c + 1)];
    };
    // GDScript arrays accept negative indices (counted from the end).
    auto pick = [&](double v) -> const Color& {
        int i = static_cast<int>(std::floor(v * (n_colors - 1)));
        if (i < 0) i += n_colors;
        return scheme_[std::clamp(i, 0, n_colors - 1)];
    };
    auto d = [](const Color& p, const Color& q) {
        return (std::fabs(static_cast<double>(p.r) - q.r) + std::fabs(static_cast<double>(p.g) - q.g)) +
               std::fabs(static_cast<double>(p.b) - q.b);
    };
    for (int y = 0; y < H; ++y) {
        for (int cx = 0; cx < cols; ++cx) {
            Shading& sh = shading_[static_cast<std::size_t>(y) * cols + cx];
            const double v0 = f1(cx, y);
            const double w0 = field2_[static_cast<std::size_t>(y) * cols + cx];
            sh.n = std::pow(std::fabs(v0), 1.5) * 3.0;
            sh.n2 = std::pow(std::fabs(w0), 1.5) * 3.0;
            const Color& c0 = pick(v0);
            const double diff = d(c0, pick(f1(cx, y - 1))) + d(c0, pick(f1(cx, y + 1))) +
                                d(c0, pick(f1(cx - 1, y))) + d(c0, pick(f1(cx + 1, y)));
            sh.contrast = diff > 2.0;
        }
    }
}

// ColorFiller._get_color. Written with selects instead of branches: the
// neighbour pattern of a random map is unpredictable, and mispredictions
// used to dominate the whole generator. The arithmetic (and therefore every
// rounding step) is the same as in the original.
template <bool Negative>
Color SpriteGenerator::shade(int x, int y, bool right, bool left, bool down, bool up) const {
    const int n_colors = params_.colors;
    const Shading& sh = shading_[static_cast<std::size_t>(y) * (max_col_ + 1) + col_x_[x]];
    if constexpr (!Negative) {
        double n = sh.n;
        n = down ? n : (n - 0.45) * 0.8;
        n = right ? n : (n + 0.2) * 1.1;
        n = up ? n : (n + 0.45) * 1.2;
        n = left ? n : (n + 0.2) * 1.1;
        // highlight if the palette changes a lot between neighbouring samples
        n = sh.contrast ? (n + 0.3) * 1.5 : n;
        n = std::floor(std::clamp(n, 0.0, 1.0) * (n_colors - 1));
        return scheme_[static_cast<int>(n)];
    } else {
        // (the original also updates n here, but holes only use n2)
        double n2 = sh.n2;
        n2 = down ? n2 : n2 - 0.1;
        n2 = right ? n2 : n2 + 0.1;
        n2 = up ? n2 : n2 + 0.15;
        n2 = left ? n2 : n2 + 0.1;
        n2 = sh.contrast ? (n2 + 0.3) * 1.5 : n2;
        n2 = std::floor(std::clamp(n2, 0.0, 1.0) * (n_colors - 1));
        return eye_scheme_[static_cast<int>(n2)];
    }
}

// ColorFiller._flood_fill: 4-connected components in column-major discovery
// order (the order determines draw order and animation phases). The inner
// loop is branch free: stack pushes and outline entries are written
// unconditionally and the write cursor advances by the condition.
template <bool Negative>
void SpriteGenerator::flood_fill(const uint8_t* map, std::vector<Group>& groups) {
    const int W = params_.width, H = params_.height;
    const std::size_t P = static_cast<std::size_t>(pitch_);
    const uint32_t outline = params_.outline ? 1u : 0u;
    visited_.assign(map_.size(), 0);
    uint8_t* visited = visited_.data();
    uint32_t* stack = stack_.data();
    Cell* cells = cells_.data();
    Pos* outl = outlines_.data();
    uint32_t nc = n_cells_, no = n_outlines_;

    for (int x0 = 0; x0 < W; ++x0) {
        for (int y0 = 0; y0 < H; ++y0) {
            const std::size_t start = idx(x0, y0);
            if (visited[start]) continue;
            visited[start] = 1;
            if (!map[start]) continue;

            Group g;
            g.cell_begin = nc;
            g.outline_begin = no;
            bool border = false;
            std::size_t top = 0;
            stack[top++] = pack_xy(x0, y0);
            while (top) {
                const uint32_t xy = stack[--top];
                const int x = static_cast<int>(xy >> 16);
                const int y = static_cast<int>(xy & 0xFFFF);
                const std::size_t i = idx(x, y);
                const uint8_t right = map[i + 1], left = map[i - 1];
                const uint8_t down = map[i + P], up = map[i - P];

                // negative groups touching the sprite border are background
                if constexpr (Negative) border |= (x == 0) | (y == 0) | (x == W - 1) | (y == H - 1);

                const Color col = shade<Negative>(x, y, right, left, down, up);

                const int16_t sx = static_cast<int16_t>(x), sy = static_cast<int16_t>(y);
                outl[no] = Pos{sx, static_cast<int16_t>(y + 1)};
                no += outline & (down ^ 1u);
                outl[no] = Pos{static_cast<int16_t>(x + 1), sy};
                no += outline & (right ^ 1u);
                outl[no] = Pos{sx, static_cast<int16_t>(y - 1)};
                no += outline & (up ^ 1u);
                outl[no] = Pos{static_cast<int16_t>(x - 1), sy};
                no += outline & (left ^ 1u);
                cells[nc++] = Cell{sx, sy, pack(col), col};

                auto visit = [&](std::size_t j, uint32_t pxy) {
                    const uint8_t c = map[j] & (visited[j] ^ 1u);
                    visited[j] |= c;
                    stack[top] = pxy;
                    top += c;
                };
                visit(i + 1, xy + 0x10000u);
                visit(i - 1, xy - 0x10000u);
                visit(i + P, xy + 1u);
                visit(i - P, xy - 1u);
            }
            g.cell_end = nc;
            g.outline_end = no;
            g.valid = !border;
            // arr.size() and the position sum used for eye centres
            g.arr_size = static_cast<int>((nc - g.cell_begin) + (no - g.outline_begin));
            for (uint32_t k = g.cell_begin; k < nc; ++k) {
                g.sum_x += cells[k].x;
                g.sum_y += cells[k].y;
            }
            for (uint32_t k = g.outline_begin; k < no; ++k) {
                g.sum_x += outl[k].x;
                g.sum_y += outl[k].y;
            }
            groups.push_back(g);
        }
    }
    n_cells_ = nc;
    n_outlines_ = no;
}

// CellDrawer with set_eye(): entries close to the group's centre are darkened.
// (Outline entries are black, so darkening them changes nothing.)
void SpriteGenerator::apply_eye(const Group& g) {
    const float count = static_cast<float>(g.arr_size);
    const float ax = static_cast<float>(g.sum_x) / count;
    const float ay = static_cast<float>(g.sum_y) / count;
    const double cutoff = std::sqrt(static_cast<double>(g.arr_size)) * 0.3;
    for (uint32_t i = g.cell_begin; i < g.cell_end; ++i) {
        Cell& c = cells_[i];
        const float dx = ax - c.x;
        const float dy = ay - c.y;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (static_cast<double>(dist) < cutoff) {
            c.rgba = pack(darkened(c.color, 0.85f));
            c.dark = true;
        }
    }
}

// GroupDrawer._ready
void SpriteGenerator::build_layers() {
    layers_.clear();
    const int n_pos = static_cast<int>(groups_.size());
    int largest = 0;
    for (const Group& g : groups_) largest = std::max(largest, g.arr_size);

    // Body parts, drawn in reverse discovery order. Small ones are skipped.
    // (The original tries to erase them from the list but erases the wrong
    // object, so they still take part in the hole/touch test below.)
    for (int i = n_pos - 1; i >= 0; --i) {
        Group& g = groups_[i];
        g.start_time = g.arr_size + n_pos;
        g.has_start = true;
        if (g.arr_size >= largest * 0.25)
            layers_.push_back(Layer{static_cast<uint32_t>(i), false, false, g.start_time});
    }

    // Holes: drawn if fully enclosed and touching a body part; some are eyes.
    const int W = params_.width, H = params_.height;
    const int mp = W + 4;  // mask covers [-2, W+1] x [-2, H+1]
    touch_mask_.assign(static_cast<std::size_t>(mp) * (H + 4), 0);
    auto midx = [&](int x, int y) { return static_cast<std::size_t>(y + 2) * mp + (x + 2); };
    auto mark = [&](int x, int y, uint8_t v) {
        touch_mask_[midx(x + 1, y)] = v;
        touch_mask_[midx(x - 1, y)] = v;
        touch_mask_[midx(x, y + 1)] = v;
        touch_mask_[midx(x, y - 1)] = v;
    };
    const int n_neg = static_cast<int>(negative_groups_.size());

    for (int ni = 0; ni < n_neg; ++ni) {
        Group& g = negative_groups_[ni];
        g.has_start = false;
        if (!g.valid) continue;

        // group_is_touching_group(): some entry of g is 4-adjacent to some
        // entry of g2. Mark the 4-neighbourhood of g once, then probe g2.
        for (uint32_t i = g.cell_begin; i < g.cell_end; ++i) mark(cells_[i].x, cells_[i].y, 1);
        for (uint32_t i = g.outline_begin; i < g.outline_end; ++i) mark(outlines_[i].x, outlines_[i].y, 1);

        bool touching = false;
        for (Group& g2 : groups_) {
            bool t = false;
            for (uint32_t i = g2.cell_begin; i < g2.cell_end && !t; ++i)
                t = touch_mask_[midx(cells_[i].x, cells_[i].y)];
            for (uint32_t i = g2.outline_begin; i < g2.outline_end && !t; ++i)
                t = touch_mask_[midx(outlines_[i].x, outlines_[i].y)];
            if (!t) continue;
            touching = true;
            if (g.has_start) {
                g2.start_time = g.start_time;
            } else {
                g.start_time = g2.start_time;
                g.has_start = true;
            }
        }

        for (uint32_t i = g.cell_begin; i < g.cell_end; ++i) mark(cells_[i].x, cells_[i].y, 0);
        for (uint32_t i = g.outline_begin; i < g.outline_end; ++i) mark(outlines_[i].x, outlines_[i].y, 0);

        if (touching) {
            const bool eye = (g.arr_size + n_neg) % 5 >= 3;
            layers_.push_back(Layer{static_cast<uint32_t>(ni), true, eye, g.start_time});
            if (eye) apply_eye(g);
        }
    }
}

template <typename Fn>
void SpriteGenerator::for_each_layer_pixel(const Layer& layer, Fn&& fn) const {
    const Group& g = layer.negative ? negative_groups_[layer.group] : groups_[layer.group];
    // Outline entries never share a position with a cell of the same group,
    // so drawing them first is equivalent to the original interleaved order.
    for (uint32_t i = g.outline_begin; i < g.outline_end; ++i) fn(outlines_[i].x, outlines_[i].y, kBlack);
    for (uint32_t i = g.cell_begin; i < g.cell_end; ++i) fn(cells_[i].x, cells_[i].y, cells_[i].rgba);
}

void SpriteGenerator::render(Image& out) const {
    out.resize(image_width(), image_height());
    const int iw = out.width;
    uint8_t* px = out.rgba.data();
    for (const Layer& layer : layers_)
        for_each_layer_pixel(layer, [&](int x, int y, uint32_t c) {
            std::memcpy(px + (static_cast<std::size_t>(y + 1) * iw + (x + 1)) * 4, &c, 4);
        });
}

void SpriteGenerator::render_frame(Image& out, int frame, int frames, float amplitude) const {
    const int margin = static_cast<int>(std::ceil(std::max(0.0f, amplitude)));
    out.resize(image_width(), image_height() + 2 * margin);
    const int iw = out.width;
    uint8_t* px = out.rgba.data();
    for (const Layer& layer : layers_) {
        const int off = classic_bob_offset(layer.lifetime, frame, frames, amplitude);
        for_each_layer_pixel(layer, [&](int x, int y, uint32_t c) {
            const int yy = y + 1 + margin + off;
            std::memcpy(px + (static_cast<std::size_t>(yy) * iw + (x + 1)) * 4, &c, 4);
        });
    }
}

void SpriteGenerator::render_strip(Image& out, int frames, float amplitude) const {
    frames = std::max(frames, 1);
    Image frame;
    for (int f = 0; f < frames; ++f) {
        render_frame(frame, f, frames, amplitude);
        if (f == 0) out.resize(frame.width * frames, frame.height);
        blit(out, frame, f * frame.width, 0);
    }
}

std::vector<SpriteGenerator::LayerInfo> SpriteGenerator::layers() const {
    std::vector<LayerInfo> out;
    out.reserve(layers_.size());
    for (const Layer& l : layers_) out.push_back(LayerInfo{l.lifetime, l.eye, l.negative});
    return out;
}

std::vector<uint8_t> SpriteGenerator::cell_map() const {
    const int W = params_.width, H = params_.height;
    std::vector<uint8_t> out(static_cast<std::size_t>(W) * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) out[static_cast<std::size_t>(y) * W + x] = map_[idx(x, y)];
    return out;
}

void SpriteGenerator::generate_name() { name_ = spritegen::generate_name(rng_); }

void SpriteGenerator::export_model(SpriteModel& m) const {
    // the model is reused between sprites: reset everything a pass may add
    m.eyes.clear();
    m.chains.clear();
    m.rig.clear();
    m.ramps = Ramps{};
    m.smooth_shading = false;
    m.body = BodyPlan::Classic;
    m.natural_anim = AnimStyle::Idle;
    m.light = Light::TopLeft;
    m.wing_shoulder = m.wing_span = 0;
    m.outline_lit_dirs = (1u << 2) | (1u << 3);
    m.width = params_.width;
    m.height = params_.height;
    m.seed = seed_;
    m.name = name_;
    m.outline = params_.outline;
    m.parts.resize(layers_.size());
    for (std::size_t i = 0; i < layers_.size(); ++i) {
        const Layer& l = layers_[i];
        const Group& g = l.negative ? negative_groups_[l.group] : groups_[l.group];
        Part& p = m.parts[i];
        p.reset();
        p.kind = l.negative ? PartKind::Hole : PartKind::Body;
        p.classic_eye = l.eye;
        p.classic_layer = static_cast<int16_t>(i);
        p.lifetime = l.lifetime;
        p.arr_size = g.arr_size;
        p.outline = params_.outline;
        p.cells.reserve(g.cell_end - g.cell_begin);
        for (uint32_t k = g.cell_begin; k < g.cell_end; ++k)
            p.cells.push_back(ModelCell{cells_[k].x, cells_[k].y, cells_[k].rgba, 0.0f, 0,
                                        static_cast<uint8_t>(cells_[k].dark ? ModelCell::kClassicPupil : 0)});
    }
    ClassicInfo& ci = m.classic;
    ci.scheme = scheme_;
    ci.eye_scheme = eye_scheme_;
    ci.noise_seed[0] = noise_seed_[0];
    ci.noise_seed[1] = noise_seed_[1];
    ci.max_col = max_col_;
    ci.field1_cols = n1_cols_;
    ci.field1 = field1_;
    ci.col_x = col_x_;
    m.rebuild_labels();
    m.compute_relations();
}

}  // namespace spritegen
