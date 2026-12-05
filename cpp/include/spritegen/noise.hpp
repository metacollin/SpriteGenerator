// OpenSimplex 2D noise, bit-compatible with Godot 3.x's OpenSimplexNoise
// (which wraps Stephen M. Cameron's C port of Kurt Spencer's OpenSimplex).
//
// The single-octave kernel has a scalar implementation and an AVX-512
// implementation that evaluates 8 points per instruction.  Both perform the
// exact same IEEE-754 operations in the same order, so their results are
// bit-identical (build with -ffp-contract=off so the compiler does not fuse
// multiply/adds behind our back).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace spritegen {

struct OsnContext {
    alignas(64) int32_t perm[256];

    // open_simplex_noise(seed, ctx): permutation table from a 64-bit seed.
    void init(int64_t seed);
    // Same result, written exactly like the C reference (slow 64-bit divides).
    void init_reference(int64_t seed);
};

// Single octave of 2D OpenSimplex noise.
double osn_noise2(const OsnContext& ctx, double x, double y);

// Evaluates osn_noise2 for n points. Uses AVX-512 when compiled for it.
void osn_noise2_batch(const OsnContext& ctx, const double* x, const double* y, double* out,
                      std::size_t n);

// Scalar reference version of osn_noise2_batch (always available; used by tests).
void osn_noise2_batch_scalar(const OsnContext& ctx, const double* x, const double* y, double* out,
                             std::size_t n);

// True when osn_noise2_batch uses the AVX-512 kernel.
bool osn_simd_enabled();

// Fractal noise matching Godot's OpenSimplexNoise resource.
class OpenSimplexNoise {
public:
    static constexpr int kMaxOctaves = 9;

    int octaves = 3;
    float period = 64.0f;
    float persistence = 0.5f;
    float lacunarity = 2.0f;

    // Godot's `_get_octave_noise_2d` narrows each octave to float before the
    // octaves are summed. Setting this to true instead keeps the octave in
    // double precision for the multiply-add (only useful to compare against
    // other engine builds; the default matches Godot 3.x).
    bool octave_in_double = false;

    // Godot: `noise.seed = randi()` -- the int64 from randi() lands in an
    // `int` setter, i.e. it is truncated to 32 bits.
    void set_seed(int32_t seed);

    // OpenSimplexNoise::get_noise_2d
    float get_noise_2d(float x, float y);

    // Batched get_noise_2d over n points; identical results to the scalar call.
    void get_noise_2d_batch(const float* x, const float* y, float* out, std::size_t n);

private:
    OsnContext ctx_[kMaxOctaves];
    int32_t seed_ = 0;
    int initialized_ = 0;  // number of contexts initialized for seed_

    void ensure_contexts();

    // scratch for the batched evaluation
    std::vector<float> fx_, fy_;
    std::vector<double> dx_, dy_, val_;
};

}  // namespace spritegen
